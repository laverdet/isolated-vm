/* eslint-disable @typescript-eslint/unbound-method */
import type { UnboundOf } from "./utility.js";
import { makeFreeFunction } from "./utility.js";

// BigInt
const BigIntPrototype = BigInt.prototype;
export const BigIntValueOf: UnboundOf<bigint, "valueOf"> = makeFreeFunction(BigIntPrototype.valueOf);

// Boolean
export const Boolean: BooleanConstructor = globalThis.Boolean;
const BooleanPrototype = Boolean.prototype;
export const BooleanValueOf: UnboundOf<boolean, "valueOf"> = makeFreeFunction(BooleanPrototype.valueOf);

// Number
export const Number: NumberConstructor = globalThis.Number;
const NumberPrototype = Number.prototype;
export const Number_MAX_SAFE_INTEGER: number = Number.MAX_SAFE_INTEGER;
export const NumberIsFinite: typeof Number.isFinite = Number.isFinite;
export const NumberIsNaN: typeof Number.isNaN = Number.isNaN;
export const NumberIsSafeInteger: typeof Number.isSafeInteger = Number.isSafeInteger;
export const NumberParseFloat: typeof Number.parseFloat = Number.parseFloat;
export const NumberParseInt: typeof Number.parseInt = Number.parseInt;
export const NumberToFixed: UnboundOf<number, "toFixed"> = makeFreeFunction(NumberPrototype.toFixed);
export const NumberToString: UnboundOf<number, "toString"> = makeFreeFunction(NumberPrototype.toString);
export const NumberValueOf: UnboundOf<number, "valueOf"> = makeFreeFunction(NumberPrototype.valueOf);

// String
export const String: StringConstructor = globalThis.String;
const StringPrototype = String.prototype;
export const StringFromCharCode: typeof String.fromCharCode = String.fromCharCode;

export const StringCharCodeAt: UnboundOf<string, "charCodeAt"> = makeFreeFunction(StringPrototype.charCodeAt);
export const StringIncludes: UnboundOf<string, "includes"> = makeFreeFunction(StringPrototype.includes);
export const StringIndexOf: UnboundOf<string, "indexOf"> = makeFreeFunction(StringPrototype.indexOf);
export const StringPadEnd: UnboundOf<string, "padEnd"> = makeFreeFunction(StringPrototype.padEnd);
export const StringPadStart: UnboundOf<string, "padStart"> = makeFreeFunction(StringPrototype.padStart);
export const StringRepeat: UnboundOf<string, "repeat"> = makeFreeFunction(StringPrototype.repeat);
export const StringSlice: UnboundOf<string, "slice"> = makeFreeFunction(StringPrototype.slice);
export const StringStartsWith: UnboundOf<string, "startsWith"> = makeFreeFunction(StringPrototype.startsWith);
export const StringToLowerCase: UnboundOf<string, "toLowerCase"> = makeFreeFunction(StringPrototype.toLowerCase);
export const StringToUpperCase: UnboundOf<string, "toUpperCase"> = makeFreeFunction(StringPrototype.toUpperCase);
export const StringToWellFormed: UnboundOf<string, "toWellFormed"> = makeFreeFunction(StringPrototype.toWellFormed);
export const StringValueOf: UnboundOf<string, "valueOf"> = makeFreeFunction(StringPrototype.valueOf);

// Symbol
const SymbolPrototype = Symbol.prototype;
export const SymbolAsyncIterator: typeof Symbol.asyncIterator = Symbol.asyncIterator;
export const SymbolFor: typeof Symbol.for = Symbol.for;
export const SymbolIterator: typeof Symbol.iterator = Symbol.iterator;
export const SymbolSpecies: typeof Symbol.species = Symbol.species;
export const SymbolToStringTag: typeof Symbol.toStringTag = Symbol.toStringTag;
export const SymbolToString: UnboundOf<symbol, "toString"> = makeFreeFunction(SymbolPrototype.toString);
export const SymbolValueOf: UnboundOf<symbol, "valueOf"> = makeFreeFunction(SymbolPrototype.valueOf);
