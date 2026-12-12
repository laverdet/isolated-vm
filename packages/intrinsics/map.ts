/* eslint-disable @typescript-eslint/unbound-method */
import { makeFreeFunction } from "./utility.js";

export const Map: MapConstructor = globalThis.Map;
const MapPrototype: Map<any, any> = Map.prototype;

export const MapDelete: <K, V>(subject: Map<K, V>, key: K) => boolean = makeFreeFunction(MapPrototype.delete);
export const MapGet: <K, V>(subject: Map<K, V>, key: K) => V | undefined = makeFreeFunction(MapPrototype.get);
export const MapSet: <K, V>(subject: Map<K, V>, key: K, value: V) => Map<K, V> = makeFreeFunction(MapPrototype.set);
