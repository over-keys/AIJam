#pragma once
// Delay-load from this VST3's binary directory, not the DAW executable directory.
// Scanner and project restore remain usable even if CUDA DLLs are unavailable.
#include <audiocpp.h>
#include <windows.h>
#include <filesystem>
#include <stdexcept>
#include <string>
namespace jam {
#define JAM_API_NAMES(X) X(last_error) X(registry_create) X(registry_free) X(model_load_utf8) X(model_free) X(model_supports) X(session_create) X(session_free) X(request_create) X(request_free) X(request_set_audio) X(request_set_text) X(request_set_option) X(stream_start) X(stream_update_mrt3_controls) X(stream_policy) X(stream_push) X(stream_reset) X(event_free) X(event_as_result) X(result_audio) X(abi_version)
struct AudioCppApi {
    HMODULE lib=nullptr;
#define DECLARE(name) decltype(&::audiocpp_##name) name=nullptr;
    JAM_API_NAMES(DECLARE)
#undef DECLARE
    AudioCppApi(){
        HMODULE self=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&anchor),&self))throw std::runtime_error("Cannot locate AI Jam VST3 module");
        wchar_t path[32768];auto len=GetModuleFileNameW(self,path,32768);
        if(!len||len>=32768)throw std::runtime_error("Cannot locate AI Jam VST3 directory");
        auto dll=std::filesystem::path(path).parent_path()/L"audiocpp.dll";
        lib=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!lib)throw std::runtime_error("Cannot load audiocpp.dll / CUDA dependencies (Windows error "+std::to_string(GetLastError())+"). See VST3 guide.");
        try {
#define LOAD(name) name=reinterpret_cast<decltype(name)>(GetProcAddress(lib,"audiocpp_" #name));if(!name)throw std::runtime_error("Missing audio.cpp ABI: " #name);
            JAM_API_NAMES(LOAD)
#undef LOAD
            auto v=abi_version();if((v>>16)!=0||((v>>8)&255)<6)throw std::runtime_error("Incompatible audio.cpp ABI; use the pinned engine build");
        } catch(...){FreeLibrary(lib);lib=nullptr;throw;}
    }
    ~AudioCppApi(){if(lib)FreeLibrary(lib);}
    static void anchor(){}
    static AudioCppApi& get(){static AudioCppApi api;return api;}
};
// Local forwarding functions satisfy the existing Engine's compile-time RAII deleters.
#define WRAP(ret,name,args,call) inline ret audiocpp_##name args {return AudioCppApi::get().name call;}
WRAP(const char*,last_error,(),())
WRAP(audiocpp_status,registry_create,(const char* c,audiocpp_registry** r),(c,r))
WRAP(void,registry_free,(audiocpp_registry* r),(r))
WRAP(audiocpp_status,model_load_utf8,(audiocpp_registry* r,const char* p,const audiocpp_model_config* c,const audiocpp_options* o,audiocpp_model** m),(r,p,c,o,m))
WRAP(void,model_free,(audiocpp_model* m),(m))
WRAP(int,model_supports,(const audiocpp_model* m,const char* t,const char* mode),(m,t,mode))
WRAP(audiocpp_status,session_create,(const audiocpp_model* m,const char* t,const char* mode,const audiocpp_backend_config* b,const audiocpp_options* o,audiocpp_session** s),(m,t,mode,b,o,s))
WRAP(void,session_free,(audiocpp_session* s),(s))
WRAP(audiocpp_request*,request_create,(),())
WRAP(void,request_free,(audiocpp_request* r),(r))
WRAP(audiocpp_status,request_set_audio,(audiocpp_request* r,const float* p,size_t n,int sr,int c),(r,p,n,sr,c))
WRAP(audiocpp_status,request_set_text,(audiocpp_request* r,const char* t,const char* l),(r,t,l))
WRAP(audiocpp_status,request_set_option,(audiocpp_request* r,const char* k,const char* v),(r,k,v))
WRAP(audiocpp_status,stream_start,(audiocpp_session* s,const audiocpp_request* r),(s,r))
WRAP(audiocpp_status,stream_update_mrt3_controls,(audiocpp_session* s,const audiocpp_request* r),(s,r))
WRAP(audiocpp_status,stream_policy,(const audiocpp_session* s,audiocpp_stream_input_kind* i,audiocpp_stream_output_kind* o,int64_t* n,double* d),(s,i,o,n,d))
WRAP(audiocpp_status,stream_push,(audiocpp_session* s,const float* p,size_t n,int r,int c,int64_t i,audiocpp_event** e),(s,p,n,r,c,i,e))
WRAP(audiocpp_status,stream_reset,(audiocpp_session* s),(s))
WRAP(void,event_free,(audiocpp_event* e),(e))
WRAP(const audiocpp_result*,event_as_result,(const audiocpp_event* e),(e))
WRAP(audiocpp_status,result_audio,(const audiocpp_result* r,const float** p,size_t* n,int* s,int* c),(r,p,n,s,c))
#undef WRAP
#undef JAM_API_NAMES
}
