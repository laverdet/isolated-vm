/* eslint-disable @typescript-eslint/unbound-method */
import { makeFreeFunction } from "./utility.js";

export const WeakRef: WeakRefConstructor = globalThis.WeakRef;
const WeakRefPrototype: WeakRef<any> = WeakRef.prototype;

export const WeakRefDeref: <Type extends WeakKey>(subject: WeakRef<Type>) => Type | undefined = makeFreeFunction(WeakRefPrototype.deref);
