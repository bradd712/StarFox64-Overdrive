#ifndef MODDING_H
#define MODDING_H
/* Host shim: lets src/overdrive/od_ui.c build natively against recorded recompui stubs. */
#define RECOMP_IMPORT(mod, decl) decl;
#endif
