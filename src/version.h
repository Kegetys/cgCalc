// cgCalc - version and author, shown in the UI. Also used by cgCalc.rc (VERSIONINFO), CMakeLists.txt (packages),
// the Android build (versionName) and tools/build-release.ps1, which read the two numbers below.
// (cgCalc.manifest has its own version.)
#pragma once

#define CGCALC_VERSION_MAJOR  1
#define CGCALC_VERSION_MINOR  1

#define CGCALC_STR2(x) #x
#define CGCALC_STR(x) CGCALC_STR2(x)
#define CGCALC_VERSION_NUM  CGCALC_STR(CGCALC_VERSION_MAJOR) "." CGCALC_STR(CGCALC_VERSION_MINOR)   // "1.1"
#define CGCALC_VERSION  "v" CGCALC_VERSION_NUM
#define CGCALC_AUTHOR   "Keijo 'Kegetys' Ruotsalainen"

#define CGCALC_VERSION_W  L"" CGCALC_VERSION
#define CGCALC_VERSION_NUM_W  L"" CGCALC_VERSION_NUM   // without the "v", next to the logo
#define CGCALC_BYLINE_W   L"cgCalc " CGCALC_VERSION " prompted by " CGCALC_AUTHOR
