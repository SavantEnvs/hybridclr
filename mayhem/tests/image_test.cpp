// Known-answer tests for hybridclr's metadata image loaders (RawImage, PDBImage), run by
// mayhem/test.sh. Fixtures: tests/System.ValueTuple.dll (a .NET reference-assembly facade, MIT,
// dotnet/runtime) and tests/sample.pdb (written by tests/make_pdb.py; its contents are documented there).
// Prints one "PASS <name>" / "FAIL <name>: ..." line per test and a "SUMMARY passed=N failed=M" line.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "hybridclr/interpreter/InterpreterDefs.h"
#include "hybridclr/metadata/PDBImage.h"
#include "hybridclr/metadata/RawImage.h"

using namespace hybridclr::metadata;

static int g_pass, g_fail;

static void check(bool ok, const char* name, const std::string& detail = "")
{
    if (ok)
    {
        ++g_pass;
        printf("PASS %s\n", name);
    }
    else
    {
        ++g_fail;
        printf("FAIL %s: %s\n", name, detail.c_str());
    }
}

static std::vector<uint8_t> readFile(const std::string& path)
{
    std::vector<uint8_t> v;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return v;
    uint8_t buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        v.insert(v.end(), buf, buf + n);
    fclose(f);
    return v;
}

static void* dup(const std::vector<uint8_t>& v, size_t n)
{
    void* p = malloc(n ? n : 1);
    memcpy(p, v.data(), n);
    return p;
}

static void testRawImage(const std::string& dir)
{
    std::vector<uint8_t> dll = readFile(dir + "/System.ValueTuple.dll");
    check(dll.size() > 1024, "dll_fixture_present");
    if (dll.size() <= 1024)
        return;
    {
        RawImage img;
        LoadImageErrorCode err = img.Load(dup(dll, dll.size()), dll.size());
        check(err == LoadImageErrorCode::OK, "dll_load_ok", "err=" + std::to_string((int)err));
        if (err != LoadImageErrorCode::OK)
            return;
        check(img.GetTableRowNum(TableType::MODULE) == 1, "dll_one_module_row");
        check(img.GetTableRowNum(TableType::ASSEMBLY) == 1, "dll_one_assembly_row");
        TbModule mod = img.ReadModule(1);
        check(!strcmp(img.GetStringFromRawIndex(mod.name), "System.ValueTuple.dll"), "dll_module_name",
              img.GetStringFromRawIndex(mod.name));
        TbAssembly as = img.ReadAssembly(1);
        check(!strcmp(img.GetStringFromRawIndex(as.name), "System.ValueTuple"), "dll_assembly_name",
              img.GetStringFromRawIndex(as.name));
        check(img.GetEntryPointToken() == 0, "dll_library_has_no_entry_point");
        // A type-forwarding facade: every ValueTuple`1..8 is an ExportedType forwarded to the core library.
        int forwarded = 0;
        for (uint32_t r = 1; r <= img.GetTableRowNum(TableType::EXPORTEDTYPE); r++)
        {
            TbExportedType et = img.ReadExportedType(r);
            const char* n = img.GetStringFromRawIndex(et.typeName);
            if (!strncmp(n, "ValueTuple`", 11) && !strcmp(img.GetStringFromRawIndex(et.typeNamespace), "System"))
                ++forwarded;
        }
        check(forwarded == 8, "dll_forwards_valuetuple_1_to_8", "forwarded=" + std::to_string(forwarded));
    }
    {
        RawImage img;
        uint32_t lfanew = dll[0x3c] | dll[0x3d] << 8 | dll[0x3e] << 16 | (uint32_t)dll[0x3f] << 24;
        size_t cut = lfanew + 8; // inside the COFF file header
        check(img.Load(dup(dll, cut), cut) == LoadImageErrorCode::BAD_IMAGE, "dll_truncated_rejected");
    }
    {
        std::vector<uint8_t> bad = dll;
        uint32_t lfanew = bad[0x3c] | bad[0x3d] << 8 | bad[0x3e] << 16 | (uint32_t)bad[0x3f] << 24;
        bad[lfanew] = 'X'; // "PE\0\0" signature
        RawImage img;
        check(img.Load(dup(bad, bad.size()), bad.size()) == LoadImageErrorCode::BAD_IMAGE, "dll_bad_pe_signature_rejected");
    }
}

static void testPdb(const std::string& dir)
{
    std::vector<uint8_t> pdb = readFile(dir + "/sample.pdb");
    check(!pdb.empty(), "pdb_fixture_present");
    if (pdb.empty())
        return;
    PDBImage img;
    LoadImageErrorCode err = img.Load(dup(pdb, pdb.size()), pdb.size());
    check(err == LoadImageErrorCode::OK, "pdb_load_ok", "err=" + std::to_string((int)err));
    if (err != LoadImageErrorCode::OK)
        return;
    check(img.GetTableRowNum(TableType::DOCUMENT) == 1, "pdb_one_document");
    check(img.GetTableRowNum(TableType::METHODDEBUGINFORMATION) == 2, "pdb_two_methods");

    static hybridclr::byte codes[64];
    hybridclr::interpreter::InterpMethodInfo imi = {};
    imi.codes = codes;
    imi.codeLength = sizeof(codes);
    il2cpp::utils::dynamic_array<ILMapper> ilMapper;
    ilMapper.push_back({0, 0});
    ilMapper.push_back({20, 5});
    MethodInfo mi;
    memset(&mi, 0, sizeof(mi));
    mi.token = 0x06000001;
    mi.interpData = &imi;
    img.SetMethodDebugInfo(&mi, ilMapper);

    Il2CppStackFrameInfo f1 = {};
    img.SetupStackFrameInfo(&mi, codes + 2, f1); // IR 2 -> IL 0 -> first sequence point
    check(f1.sourceCodeLineNumber == 10, "pdb_il0_line10", "line=" + std::to_string(f1.sourceCodeLineNumber));
    check(f1.filePath && !strcmp(f1.filePath, "/src/Program.cs"), "pdb_document_name", f1.filePath ? f1.filePath : "(null)");
    Il2CppStackFrameInfo f2 = {};
    img.SetupStackFrameInfo(&mi, codes + 20, f2); // IR 20 -> IL 5, minus 1 for the call -> IL 4
    check(f2.ilOffset == 4, "pdb_il_offset_4", "il=" + std::to_string(f2.ilOffset));
    check(f2.sourceCodeLineNumber == 12, "pdb_il4_line12", "line=" + std::to_string(f2.sourceCodeLineNumber));

    MethodInfo mi2;
    memset(&mi2, 0, sizeof(mi2));
    mi2.token = 0x06000002;
    mi2.interpData = &imi;
    img.SetMethodDebugInfo(&mi2, ilMapper);
    Il2CppStackFrameInfo f3 = {};
    f3.sourceCodeLineNumber = -1;
    img.SetupStackFrameInfo(&mi2, codes + 2, f3);
    check(f3.sourceCodeLineNumber == 0, "pdb_method_without_points_line0", "line=" + std::to_string(f3.sourceCodeLineNumber));

    PDBImage bad;
    std::vector<uint8_t> b = pdb;
    b[0] ^= 0xff; // metadata root signature
    check(bad.Load(dup(b, b.size()), b.size()) == LoadImageErrorCode::BAD_IMAGE, "pdb_bad_signature_rejected");
}

int main(int argc, char** argv)
{
    std::string dir = argc > 1 ? argv[1] : "mayhem/tests";
    testRawImage(dir);
    testPdb(dir);
    printf("SUMMARY passed=%d failed=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
