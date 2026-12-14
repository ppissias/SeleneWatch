// Test-only Windows x64 DLL for the real ToupTek adapter. Fail the option
// immediately after opening. A retry succeeds only after exactly one close.
namespace {
int opened = 0;
int closed = 0;
}

extern "C" void* Toupcam_Open(const wchar_t*)
{
    if (opened != closed) return nullptr;
    ++opened;
    return &opened;
}

extern "C" long Toupcam_put_Option(void*, unsigned, int)
{
    return opened == 1 ? -1 : 0;
}

extern "C" void Toupcam_Close(void* handle)
{
    if (handle == &opened) ++closed;
}

// The loader resolves the remaining exports at startup. No camera calls
// other than the three above should occur during this test.
extern "C" void unusedExport() {}
