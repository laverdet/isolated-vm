/* eslint-disable @typescript-eslint/unbound-method */
import { makeFreeFunction } from "./utility.js";

export const WeakRefConstructor = WeakRef;
export const WeakRefDeref: <Type extends WeakKey>(thisArg: WeakRef<Type>) => Type | undefined = makeFreeFunction(WeakRef.prototype.deref);
