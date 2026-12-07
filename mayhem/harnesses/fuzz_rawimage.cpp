// Fuzz hybridclr's .NET assembly loader front end: RawImage::Load parses the PE/COFF headers,
// section table, CLI header, metadata root, stream headers and #~ table schema of the bytes given to
// Assembly.Load(byte[]) / RuntimeApi.LoadMetadataForAOTAssembly. On success the tables and heaps
// are walked as the runtime would.
#include <stdexcept>

#include "image_walk.h"
#include "hybridclr/metadata/RawImage.h"

static int FuzzOne(const uint8_t* data, size_t size)
{
    fuzzwalk::Walker<hybridclr::metadata::RawImage> img;
    if (img.Load(fuzzwalk::CopyInput(data, size), size) == hybridclr::metadata::LoadImageErrorCode::OK)
        img.WalkTables();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    try
    {
        return FuzzOne(data, size);
    }
    catch (const std::runtime_error&)
    {
        // the stubbed vm::Exception::Raise: the runtime would raise a managed exception here
        return 0;
    }
}
