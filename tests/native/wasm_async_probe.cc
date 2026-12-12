#include <v8.h>

namespace {

void Pending(const v8::FunctionCallbackInfo<v8::Value>& info) {
	info.GetReturnValue().Set(info.GetIsolate()->HasPendingBackgroundTasks());
}

} // namespace

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

extern "C" EXPORT void InitForContext(v8::Isolate* isolate, v8::Local<v8::Context> context, v8::Local<v8::Object> target) {
	auto fn = v8::Function::New(context, Pending).ToLocalChecked();
	target->Set(context, v8::String::NewFromUtf8Literal(isolate, "pending"), fn).Check();
}
