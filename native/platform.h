#pragma once
// NativeAOT's minimal Unix types normally arrive with FEATURE_EVENT_TRACE.
// Building without the tracing provider still needs this alias for daccess.h.
using LPVOID = void *;
