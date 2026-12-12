/* eslint-disable @typescript-eslint/unbound-method */
import type { UnboundOf } from "./utility.js";
import { makeFreeFunction } from "./utility.js";

// Boolean
export const Boolean: BooleanConstructor = globalThis.Boolean;

// Number
export const Number: NumberConstructor = globalThis.Number;
export const Number_MAX_SAFE_INTEGER: number = Number.MAX_SAFE_INTEGER;
export const NumberIsFinite: typeof Number.isFinite = Number.isFinite;
export const NumberIsNaN: typeof Number.isNaN = Number.isNaN;
export const NumberIsSafeInteger: typeof Number.isSafeInteger = Number.isSafeInteger;

// String
export const String: StringConstructor = globalThis.String;
const StringPrototype = String.prototype;
export const StringFromCharCode: typeof String.fromCharCode = String.fromCharCode;

export const StringCharCodeAt: UnboundOf<string["charCodeAt"], string> = makeFreeFunction(StringPrototype.charCodeAt);
export const StringSlice: UnboundOf<string["slice"], string> = makeFreeFunction(StringPrototype.slice);
export const StringToWellFormed: UnboundOf<string["toWellFormed"], string> = makeFreeFunction(StringPrototype.toWellFormed);

// Symbol
export const SymbolAsyncIterator: typeof Symbol.asyncIterator = Symbol.asyncIterator;
export const SymbolIterator: typeof Symbol.iterator = Symbol.iterator;
export const SymbolSpecies: typeof Symbol.species = Symbol.species;
export const SymbolToStringTag: typeof Symbol.toStringTag = Symbol.toStringTag;
