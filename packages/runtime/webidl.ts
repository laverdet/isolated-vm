// https://webidl.spec.whatwg.org/
export type { CallbackFunction, Dictionary } from "./webidl/arguments.js";
export { assertCallbackFunction, assertDictionary, assertObject, coerceByteString, coerceClampLongLong, coerceEnforceRangeUnsignedLongLong, coerceLong, coerceLongLong, iterableFromMethod, requireArguments } from "./webidl/arguments.js";
export { InternalParameter, defineConstants, defineInterface, defineInternal, exposeInterface, exposeNamespace } from "./webidl/interface.js";
