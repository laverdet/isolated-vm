import type { UnboundOf } from "./utility.js";
import { makeFreeFunction } from "./utility.js";

export const ArrayPrototype: any[] = Array.prototype;
export const ArrayIsArray: typeof Array.isArray = Array.isArray;

export const ArrayIncludes: <Type>(subject: readonly Type[], searchElement: Type, fromIndex?: number) => boolean = makeFreeFunction(ArrayPrototype.includes);
export const ArrayIndexOf: <Type>(subject: readonly Type[], searchElement: Type, fromIndex?: number) => number = makeFreeFunction(ArrayPrototype.indexOf);
export const ArrayJoin: UnboundOf<readonly unknown[], "join"> = makeFreeFunction(ArrayPrototype.join);
export const ArrayMap: <Type, Result>(subject: readonly Type[], callback: (value: Type, index: number) => Result) => Result[] = makeFreeFunction(ArrayPrototype.map);
export const ArrayPop: <Type>(subject: Type[]) => Type | undefined = makeFreeFunction(ArrayPrototype.pop);
export const ArrayPush: <Type>(subject: Type[], ...items: Type[]) => number = makeFreeFunction(ArrayPrototype.push);
export const ArrayShift: <Type>(subject: Type[]) => Type | undefined = makeFreeFunction(ArrayPrototype.shift);
export const ArraySlice: <Type>(subject: readonly Type[], start?: number, end?: number) => Type[] = makeFreeFunction(ArrayPrototype.slice);
export const ArraySort: <Type>(subject: Type[], compare?: (left: Type, right: Type) => number) => Type[] = makeFreeFunction(ArrayPrototype.sort);
export const ArraySplice: <Type>(subject: Type[], start: number, deleteCount: number, ...items: Type[]) => Type[] = makeFreeFunction(ArrayPrototype.splice);
