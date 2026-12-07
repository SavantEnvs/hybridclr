// Shared post-Load walk for the hybridclr metadata image harnesses.
//
// After RawImageBase::Load() accepts an image, the runtime (InterpreterImage) reads every
// metadata table row and resolves string / blob heap indices from those rows. This walk does the
// same through the image's own accessors: every row of every present table is decoded with the
// row schema Load() computed, and each column that names a heap is resolved when the index is
// inside the (Load-validated) heap, as the runtime's metadata lookups would.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hybridclr/metadata/RawImageBase.h"

namespace fuzzwalk
{
using namespace hybridclr::metadata;

template <typename Img>
struct Walker : public Img
{
    using RawImageBase::_streamBlobHeap;
    using RawImageBase::_streamStringHeap;
    using RawImageBase::_streamGuidHeap;
    using RawImageBase::GetRowSchema;
    using RawImageBase::GetTableRowPtr;
    using RawImageBase::ReadColumn;

    volatile uint32_t sink = 0;

    void TouchString(uint32_t idx)
    {
        if (idx < _streamStringHeap.size)
            sink += (uint32_t)strlen(this->GetStringFromRawIndex(idx));
    }

    void TouchBlob(uint32_t idx)
    {
        if (idx == 0 || idx >= _streamBlobHeap.size)
            return;
        BlobReader r = this->GetBlobReaderByRawIndex(idx);
        // Load() validates the heap as a sequence of blobs; an index into the middle of one can
        // decode a length past the heap end, so only the in-heap bytes are touched here.
        const uint8_t* d = r.GetData();
        const uint8_t* end = _streamBlobHeap.data + _streamBlobHeap.size;
        for (uint32_t i = 0; i < r.GetLength() && d + i < end; i++)
            sink += d[i];
    }

    void WalkTables()
    {
        for (int t = 0; t <= MAX_TABLE_INDEX; t++)
        {
            TableType tt = (TableType)t;
            uint32_t rows = this->GetTableRowNum(tt);
            if (rows == 0)
                continue;
            const auto& schema = GetRowSchema(tt);
            for (uint32_t r = 1; r <= rows; r++)
            {
                const uint8_t* row = GetTableRowPtr(tt, r);
                for (const ColumnOffsetSize& col : schema)
                    sink += ReadColumn(row, col);
            }
        }
        // Columns with a known heap role (ECMA-335 II.22), read through the typed row readers.
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::TYPEDEF); r++)
        {
            TbTypeDef d = this->ReadTypeDef(r);
            TouchString(d.typeName);
            TouchString(d.typeNamespace);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::TYPEREF); r++)
        {
            TbTypeRef d = this->ReadTypeRef(r);
            TouchString(d.typeName);
            TouchString(d.typeNamespace);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::METHOD); r++)
        {
            TbMethod d = this->ReadMethod(r);
            TouchString(d.name);
            TouchBlob(d.signature);
            uint32_t off;
            if (d.rva && this->TranslateRVAToImageOffset(d.rva, off, 1))
                sink += *this->GetDataPtrByImageOffset(off);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::FIELD); r++)
        {
            TbField d = this->ReadField(r);
            TouchString(d.name);
            TouchBlob(d.signature);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::MEMBERREF); r++)
        {
            TbMemberRef d = this->ReadMemberRef(r);
            TouchString(d.name);
            TouchBlob(d.signature);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::TYPESPEC); r++)
            TouchBlob(this->ReadTypeSpec(r).signature);
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::STANDALONESIG); r++)
            TouchBlob(this->ReadStandAloneSig(r).signature);
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::CUSTOMATTRIBUTE); r++)
            TouchBlob(this->ReadCustomAttribute(r).value);
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::PARAM); r++)
            TouchString(this->ReadParam(r).name);
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::ASSEMBLYREF); r++)
        {
            TbAssemblyRef d = this->ReadAssemblyRef(r);
            TouchString(d.name);
            TouchBlob(d.publicKeyOrToken);
        }
        for (uint32_t r = 1; r <= this->GetTableRowNum(TableType::ASSEMBLY); r++)
            TouchString(this->ReadAssembly(r).name);
    }
};

// The image takes ownership of the buffer and releases it with HYBRIDCLR_FREE (free) in
// ~RawImageBase, so it must come from malloc.
inline void* CopyInput(const uint8_t* data, size_t size)
{
    void* buf = malloc(size ? size : 1);
    if (size)
        memcpy(buf, data, size);
    return buf;
}
} // namespace fuzzwalk
