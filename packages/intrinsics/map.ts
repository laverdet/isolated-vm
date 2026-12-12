/* eslint-disable @typescript-eslint/unbound-method */
import type { GetterOf, UnboundOf } from "./utility.js";
import { makeFreeFunction, makeFreeGetter } from "./utility.js";

export const Map: MapConstructor = globalThis.Map;
const MapPrototype: Map<any, any> = Map.prototype;
const SetPrototype: Set<any> = Set.prototype;
const WeakMapPrototype: WeakMap<WeakKey, any> = WeakMap.prototype;
const WeakSetPrototype: WeakSet<WeakKey> = WeakSet.prototype;

export const MapDelete: <K, V>(subject: Map<K, V>, key: K) => boolean = makeFreeFunction(MapPrototype.delete);
export const MapGet: <K, V>(subject: Map<K, V>, key: K) => V | undefined = makeFreeFunction(MapPrototype.get);
export const MapSet: <K, V>(subject: Map<K, V>, key: K, value: V) => Map<K, V> = makeFreeFunction(MapPrototype.set);
export const MapSize: GetterOf<Map<unknown, unknown>, "size"> = makeFreeGetter(MapPrototype, "size");
export const SetSize: GetterOf<Set<unknown>, "size"> = makeFreeGetter(SetPrototype, "size");
export const WeakMapHas: UnboundOf<WeakMap<WeakKey, unknown>, "has"> = makeFreeFunction(WeakMapPrototype.has);
export const WeakSetHas: UnboundOf<WeakSet<WeakKey>, "has"> = makeFreeFunction(WeakSetPrototype.has);

export const MapIteratorPrototype: object = Object.getPrototypeOf(new Map().entries()) as never;
export const SetIteratorPrototype: object = Object.getPrototypeOf(new Set().entries()) as never;
