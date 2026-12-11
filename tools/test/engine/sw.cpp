#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#pragma comment(lib, "dbghelp.lib")
int main(int argc, char** argv)
{
  DWORD pid = (DWORD)atoi(argv[1]);
  HANDLE hp = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
  if (!hp) { printf("OpenProcess failed %lu\n", GetLastError()); return 1; }

  SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(hp, argv[2], TRUE);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  THREADENTRY32 te = { sizeof te };
  for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
  {
    if (te.th32OwnerProcessID != pid) continue;

    HANDLE ht = OpenThread(THREAD_ALL_ACCESS, FALSE, te.th32ThreadID);
    if (!ht) continue;

    for (int sample = 0; sample < 3; sample++)
    {
      SuspendThread(ht);
      CONTEXT ctx = {}; ctx.ContextFlags = CONTEXT_FULL;
      GetThreadContext(ht, &ctx);
      STACKFRAME64 sf = {};
      sf.AddrPC.Offset = ctx.Rip; sf.AddrPC.Mode = AddrModeFlat;
      sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat;
      sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;
      printf("=== thread %lu sample %d\n", te.th32ThreadID, sample);
      for (int i = 0; i < 25 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, hp, ht, &sf, &ctx, nullptr,
           SymFunctionTableAccess64, SymGetModuleBase64, nullptr); i++)
      {
        char buf[sizeof(SYMBOL_INFO) + 512] = {};
        SYMBOL_INFO* si = (SYMBOL_INFO*)buf; si->SizeOfStruct = sizeof(SYMBOL_INFO); si->MaxNameLen = 511;
        DWORD64 d64 = 0; DWORD d = 0; IMAGEHLP_LINE64 ln = { sizeof ln };
        const char* name = SymFromAddr(hp, sf.AddrPC.Offset, &d64, si) ? si->Name : "?";
        if (SymGetLineFromAddr64(hp, sf.AddrPC.Offset, &d, &ln))
          printf("  %s  %s:%lu\n", name, ln.FileName, ln.LineNumber);
        else printf("  %s+0x%llx\n", name, d64);
      }

      ResumeThread(ht);
      Sleep(150);
    }

    CloseHandle(ht);
  }
}
