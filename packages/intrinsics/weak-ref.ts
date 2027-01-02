/* eslint-disable @typescript-eslint/unbound-method */
import { makeFreeFunction } from "./utility.js";

export const FinalizationRegistry: FinalizationRegistryConstructor = globalThis.FinalizationRegistry;
const FinalizationRegistryPrototype: FinalizationRegistry<any> = FinalizationRegistry.prototype;

export const FinalizationRegistryRegister: <Type>(subject: FinalizationRegistry<Type>, target: WeakKey, heldValue: Type, unregisterToken?: WeakKey) => void = makeFreeFunction(FinalizationRegistryPrototype.register);
export const FinalizationRegistryUnregister: (subject: FinalizationRegistry<any>, unregisterToken: WeakKey) => boolean = makeFreeFunction(FinalizationRegistryPrototype.unregister);

export const WeakRef: WeakRefConstructor = globalThis.WeakRef;
const WeakRefPrototype: WeakRef<any> = WeakRef.prototype;

export const WeakRefDeref: <Type extends WeakKey>(subject: WeakRef<Type>) => Type | undefined = makeFreeFunction(WeakRefPrototype.deref);
