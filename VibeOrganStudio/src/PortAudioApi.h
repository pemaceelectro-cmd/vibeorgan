#pragma once
// Public PortAudio v19 ABI subset for builds with runtime libraries only.
// Prefer the official header when the development package is installed.
#if __has_include(<portaudio.h>)
#include <portaudio.h>
#else
extern "C" {
struct PaStreamCallbackTimeInfo { double inputBufferAdcTime, currentTime, outputBufferDacTime; };
using PaStream=void;
using PaStreamCallbackFlags=unsigned long;
using PaStreamCallback=int(const void*, void*, unsigned long, const PaStreamCallbackTimeInfo*, PaStreamCallbackFlags, void*);
struct PaDeviceInfo { int structVersion; const char* name; int hostApi; int maxInputChannels, maxOutputChannels; double defaultLowInputLatency, defaultLowOutputLatency, defaultHighInputLatency, defaultHighOutputLatency, defaultSampleRate; };
struct PaHostApiInfo { int structVersion, type; const char* name; int deviceCount, defaultInputDevice, defaultOutputDevice; };
struct PaStreamParameters { int device, channelCount; unsigned long sampleFormat; double suggestedLatency; void* hostApiSpecificStreamInfo; };
int Pa_Initialize(); int Pa_Terminate(); const char* Pa_GetErrorText(int);
int Pa_GetDeviceCount(); int Pa_GetDefaultOutputDevice();
const PaDeviceInfo* Pa_GetDeviceInfo(int); const PaHostApiInfo* Pa_GetHostApiInfo(int);
int Pa_IsFormatSupported(const PaStreamParameters*,const PaStreamParameters*,double);
int Pa_OpenStream(PaStream**,const PaStreamParameters*,const PaStreamParameters*,double,unsigned long,unsigned long,PaStreamCallback*,void*);
int Pa_StartStream(PaStream*); int Pa_IsStreamActive(PaStream*); int Pa_AbortStream(PaStream*); int Pa_CloseStream(PaStream*);
}
constexpr unsigned long paFloat32=1, paNoFlag=0;
constexpr unsigned long paOutputUnderflow=0x04, paOutputOverflow=0x08;
constexpr int paContinue=0, paComplete=1;
#endif
