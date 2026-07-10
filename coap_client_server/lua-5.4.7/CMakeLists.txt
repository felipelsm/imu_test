add_library(lua_lib STATIC
  lapi.c
  lcode.c
  lctype.c
  ldebug.c
  ldo.c
  ldump.c
  lfunc.c
  lgc.c
  llex.c
  lmem.c
  lobject.c
  lopcodes.c
  lparser.c
  lstate.c
  lstring.c
  ltable.c
  ltm.c
  lundump.c
  lvm.c
  lzio.c
  lauxlib.c
  lbaselib.c
#   ldblib.c
#   liolib.c
#   lmathlib.c
#   loslib.c
#   lstrlib.c
  ltablib.c
  linit.c
)

