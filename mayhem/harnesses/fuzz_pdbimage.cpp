// Fuzz hybridclr's portable PDB reader (the symbol file passed with Assembly.Load(dll, pdb)):
// PDBImage::Load parses the bare metadata root, #Pdb/#~ streams and tables; then, as the runtime
// does for each interpreted method, SetMethodDebugInfo decodes that method's sequence-point blob and
// SetupStackFrameInfo maps an IL offset to a line and resolves the Document name blob.
#include <vector>

#include <stdexcept>

#include "image_walk.h"
#include "hybridclr/metadata/PDBImage.h"
#include "hybridclr/interpreter/InterpreterDefs.h"

using namespace hybridclr::metadata;

static int FuzzOne(const uint8_t* data, size_t size)
{
    fuzzwalk::Walker<PDBImage> img;
    if (img.Load(fuzzwalk::CopyInput(data, size), size) != LoadImageErrorCode::OK)
        return 0;
    img.WalkTables();

    uint32_t methods = img.GetTableRowNum(TableType::METHODDEBUGINFORMATION);
    if (methods > 4096)
        methods = 4096; // each row allocates a MethodInfo here; the table walk above covered every row
    static hybridclr::byte codes[64];
    hybridclr::interpreter::InterpMethodInfo imi = {};
    imi.codes = codes;
    imi.codeLength = sizeof(codes);
    il2cpp::utils::dynamic_array<ILMapper> ilMapper;
    for (uint32_t i = 0; i < 8; i++)
        ilMapper.push_back({i * 8, i * 3});
    std::vector<MethodInfo> infos(methods);
    for (uint32_t r = 1; r <= methods; r++)
    {
        MethodInfo& mi = infos[r - 1];
        memset(&mi, 0, sizeof(mi));
        mi.token = 0x06000000 | r;
        mi.interpData = &imi;
        img.SetMethodDebugInfo(&mi, ilMapper);
        for (uint32_t ip = 0; ip < sizeof(codes); ip += 9)
        {
            Il2CppStackFrameInfo frame = {};
            img.SetupStackFrameInfo(&mi, codes + ip, frame);
            if (frame.filePath)
                img.sink += (uint32_t)strlen(frame.filePath);
        }
    }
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
