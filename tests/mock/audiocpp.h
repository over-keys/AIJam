#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <atomic>
#include <thread>
#include <string>
#include <map>
struct audiocpp_registry{}; struct audiocpp_model{}; struct audiocpp_session{bool active=false; int frames=0; float amplitude=0.5f;}; struct audiocpp_request{std::string role;std::map<std::string,std::string> options;}; struct audiocpp_event{bool audio=false; float amplitude=0.5f;};
struct audiocpp_model_config {const char* family_hint; const char* config_id; const char* weight_id; const char* model_spec_override;};
struct audiocpp_backend_config {const char* backend; int device,threads;};
enum audiocpp_status {AUDIOCPP_OK,AUDIOCPP_ERR_NOT_AVAILABLE,AUDIOCPP_ERR_RUNTIME};
enum audiocpp_stream_input_kind {AUDIOCPP_STREAM_INPUT_AUDIO_CHUNKS}; enum audiocpp_stream_output_kind {AUDIOCPP_STREAM_OUTPUT_PULL_EVENTS};
inline int mockLoads=0,mockSessions=0,mockStarts=0,mockResets=0,mockFreed=0,mockUpdates=0; inline bool mockFail=false;
inline std::atomic<bool> mockBlockFree{false}, mockFreeEntered{false};
inline std::string mockRole, mockPath;
inline std::map<std::string,std::string> mockOptions;
inline std::atomic<std::int64_t> mockStartSample{0};
inline std::atomic<float> mockInputL{0.f}, mockInputR{0.f};
inline const char* audiocpp_last_error(){return "mock error";}
inline audiocpp_status audiocpp_registry_create(const char*,audiocpp_registry** p){*p=new audiocpp_registry;return AUDIOCPP_OK;}
inline void audiocpp_registry_free(audiocpp_registry* p){delete p;}
inline audiocpp_status audiocpp_model_load_utf8(audiocpp_registry*,const char* path,const audiocpp_model_config*,const void*,audiocpp_model** p){mockPath=path;++mockLoads;*p=new audiocpp_model;return AUDIOCPP_OK;}
inline void audiocpp_model_free(audiocpp_model* p){
    if(mockBlockFree.load()){mockFreeEntered=true;while(mockBlockFree.load())std::this_thread::yield();}
    ++mockFreed;delete p;
}
inline int audiocpp_model_supports(audiocpp_model*,const char*,const char*){return 1;}
inline audiocpp_status audiocpp_session_create(audiocpp_model*,const char*,const char*,const audiocpp_backend_config*,const void*,audiocpp_session** p){++mockSessions;*p=new audiocpp_session;return AUDIOCPP_OK;}
inline void audiocpp_session_free(audiocpp_session* p){delete p;}
inline audiocpp_request* audiocpp_request_create(){return new audiocpp_request;}
inline void audiocpp_request_free(audiocpp_request* p){delete p;}
inline audiocpp_status audiocpp_request_set_audio(audiocpp_request*,const float*,size_t,int,int){return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_request_set_text(audiocpp_request*,const char*,const char*){return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_request_set_option(audiocpp_request* r,const char* key,const char* value){if(std::string(key)=="target_role")r->role=value;r->options[key]=value;return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_stream_start(audiocpp_session* p,const audiocpp_request* r){if(p->active||mockFail)return AUDIOCPP_ERR_RUNTIME;p->active=true;p->frames=0;mockRole=r->role;mockOptions=r->options;++mockStarts;p->amplitude=(mockStarts%2)?0.5f:0.25f;return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_stream_update_mrt3_controls(audiocpp_session* p,const audiocpp_request* r){if(!p->active)return AUDIOCPP_ERR_RUNTIME;mockRole=r->role;mockOptions=r->options;++mockUpdates;return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_stream_policy(audiocpp_session*,audiocpp_stream_input_kind* i,audiocpp_stream_output_kind* o,int64_t*,double*){*i=AUDIOCPP_STREAM_INPUT_AUDIO_CHUNKS;*o=AUDIOCPP_STREAM_OUTPUT_PULL_EVENTS;return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_stream_reset(audiocpp_session* p){p->active=false;++mockResets;return AUDIOCPP_OK;}
inline audiocpp_status audiocpp_stream_push(audiocpp_session* p,const float* input,size_t n,int,int channels,int64_t start,audiocpp_event** e){if(!p->active)return AUDIOCPP_ERR_RUNTIME;mockStartSample=start;if(n&&channels==2){mockInputL=input[0];mockInputR=input[1];}*e=new audiocpp_event{p->frames++>0,p->amplitude};return AUDIOCPP_OK;}
inline void audiocpp_event_free(audiocpp_event* p){delete p;}
inline const audiocpp_event* audiocpp_event_as_result(audiocpp_event* p){return p;}
inline audiocpp_status audiocpp_result_audio(const audiocpp_event* e,const float** p,size_t* n,int* r,int* c){static float pcm[3840]{};if(!e->audio)return AUDIOCPP_ERR_NOT_AVAILABLE;std::fill_n(pcm,3840,e->amplitude);*p=pcm;*n=1920;*r=48000;*c=2;return AUDIOCPP_OK;}
