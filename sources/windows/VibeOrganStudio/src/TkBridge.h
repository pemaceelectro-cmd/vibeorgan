#pragma once
#ifdef STUDIO_TCL_HEADERS
#include <tcl.h>
#include <tk.h>
#else
// Public Tcl/Tk 8.6 ABI subset for environments with runtime libraries only.
extern "C" {
struct Tcl_Interp;
using ClientData=void*;
using Tcl_CmdProc=int(ClientData,Tcl_Interp*,int,const char**);
using Tcl_CmdDeleteProc=void(ClientData);
void Tcl_FindExecutable(const char*);Tcl_Interp* Tcl_CreateInterp();void Tcl_DeleteInterp(Tcl_Interp*);
int Tcl_Init(Tcl_Interp*);int Tk_Init(Tcl_Interp*);void Tk_MainLoop();
int Tcl_EvalFile(Tcl_Interp*,const char*);int Tcl_Eval(Tcl_Interp*,const char*);
const char* Tcl_GetStringResult(Tcl_Interp*);const char* Tcl_SetVar(Tcl_Interp*,const char*,const char*,int);
struct Tcl_Obj;Tcl_Obj* Tcl_NewStringObj(const char*,int);void Tcl_SetObjResult(Tcl_Interp*,Tcl_Obj*);
void* Tcl_CreateCommand(Tcl_Interp*,const char*,Tcl_CmdProc*,ClientData,Tcl_CmdDeleteProc*);
char* Tcl_Merge(int,const char*const*);void Tcl_Free(char*);
}
#define TCL_OK 0
#define TCL_ERROR 1
#define TCL_GLOBAL_ONLY 1
#endif
