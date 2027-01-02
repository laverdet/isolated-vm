// https://webidl.spec.whatwg.org/
export type { CallbackFunction, Dictionary } from "./webidl/arguments.js";
export { assertCallbackFunction, assertDictionary, assertObject, coerceByteString, coerceClampLongLong, coerceEnforceRangeUnsignedLongLong, coerceEnum, coerceLong, coerceLongLong, coerceUnsignedShort, iterableFromMethod, requireArguments } from "./webidl/arguments.js";
export { copyBufferSource, isArrayBuffer } from "./webidl/buffer-source.js";
export { InternalParameter, defineConstants, defineInterface, defineInternal, exposeInterface, exposeNamespace } from "./webidl/interface.js";
