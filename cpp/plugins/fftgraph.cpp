#include "ncbind.hpp"

#define NCB_MODULE_NAME TJS_W("fftgraph.dll")

static void InitPlugin() {
    TVPExecuteScript(TJS_W("function drawFFTGraph(){}"));
}

NCB_PRE_REGIST_CALLBACK(InitPlugin);

// Force-link anchor for NCB static registration under --gc-sections
extern "C" void TVPRegisterFftgraphPluginAnchor() {}
