export module backend_napi_v8:lock;
import v8_js;

namespace backend_napi_v8 {

export class agent_environment;
using agent_lock = js::iv8::isolated::agent_lock_of<agent_environment>;
using realm_scope = js::iv8::isolated::realm_scope_of<agent_environment>;

// Context lock from any agent which can make remote handles
using remote_scope = js::iv8::context_lock_witness_of<js::iv8::isolated::isolated_platform_agent, js::iv8::remote_handle_lock>;

} // namespace backend_napi_v8
