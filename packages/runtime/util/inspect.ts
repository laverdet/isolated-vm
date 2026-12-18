// Diagnostic formatting of arbitrary values, after nodejs `util.inspect`. It is meant for the
// runtime's own console output, so only the common options are supported. Formatting never runs
// proxy traps or getters, but a `[inspect.custom]` method is invoked.
// https://github.com/nodejs/node/blob/main/lib/internal/util/inspect.js
//
// Known differences from nodejs:
// - Options `showHidden`, `customInspect`, `showProxy`, `sorted`, `getters`, and `numericSeparator`
//   are not implemented. Non-enumerable properties are never listed, `[inspect.custom]` is always
//   invoked, proxies are always shown as `Proxy(target)` without the handler, keys keep insertion
//   order, accessors are shown as `[Getter]` and never invoked, and numbers have no separators.
// - `compact` only accepts a number. nodejs also accepts `false` (every property on its own line)
//   and `true` (the legacy single-line layout).
// - `inspect.defaultOptions`, `inspect.colors`, `inspect.styles`, and `inspect.replDefaults` don't
//   exist; the defaults and the color table are fixed. `inspect.custom` is the `inspectCustom` export.
// - `format("%o", ...)` only raises `depth` to 4. nodejs also enables `showHidden` & `showProxy`.
// - `arguments` objects (`[Arguments]`), module namespaces (`[Module: null prototype]`), `DataView`
//   (`byteLength`, `byteOffset`, and `buffer`), externals (`[External: <address>]`), and the
//   undetectable `document.all` are formatted as plain objects. `URL` has no `[inspect.custom]`.
// - Errors skip nodejs's stack repair when `name` or the constructor disagree with the first line of
//   `stack`, and node_modules frames are never dimmed.
// - Array columns are measured in UTF-16 code units. nodejs measures display width, so full-width
//   and zero-width characters group differently.
/* eslint-disable @typescript-eslint/prefer-for-of -- `for-of` goes through the patchable array iterator */
import type { TypedArray } from "@isolated-vm/intrinsics";
import {
	ArrayBufferByteLength, ArrayIncludes, ArrayIsArray, ArrayJoin, ArrayPop, ArrayPush, AsyncFunctionPrototype,
	AsyncGeneratorFunctionPrototype, BigIntValueOf, BooleanValueOf, DateGetTime, DateToISOString, ErrorIsError,
	FunctionToString, GeneratorFunctionPrototype, JSONStringify, Map, MapGet, MapIteratorPrototype, MapSet, MapSize,
	MathFloor, MathMax, MathMin, MathRound, MathSqrt, Number, NumberIsNaN, NumberParseFloat, NumberParseInt,
	NumberToString, NumberValueOf, ObjectGetOwnPropertyDescriptor, ObjectGetPrototypeOf, ObjectHasOwn,
	RangeErrorPrototype, ReflectApply, ReflectOwnKeys, RegExpFlags, RegExpPrototype, RegExpSource, SetSize,
	SharedArrayBufferByteLength, String, StringCharCodeAt, StringFromCharCode, StringIncludes, StringPadEnd,
	StringPadStart, StringRepeat, StringSlice, StringValueOf, SymbolFor, SymbolToString, SymbolToStringTag,
	SymbolValueOf, TypedArrayLength, TypedArrayToStringTag, Uint8Array, WeakMapHas, WeakSetHas,
} from "@isolated-vm/intrinsics";
import { types } from "isolated-vm:runtime";

const { getOwnNonIndexProperties, getPromiseInternal, getProxyDetails, previewEntries } = types;

export interface InspectOptions {
	/** Line length at which entries are split onto separate lines. Default: 80 */
	breakLength?: number | undefined;
	/** Style the output with ANSI color codes. Default: `false` */
	colors?: boolean | undefined;
	/** Number of innermost levels which may be combined onto a single line. Default: 3 */
	compact?: number | undefined;
	/** Levels of nesting to descend into. `null` or `Infinity` is unlimited. Default: 2 */
	depth?: number | null | undefined;
	/** Maximum number of array, typed array, set, and map entries. Default: 100 */
	maxArrayLength?: number | undefined;
	/** Maximum number of string characters. Default: 10000 */
	maxStringLength?: number | undefined;
}

/** Options passed to an `[inspectCustom]` method */
export interface InspectCustomOptions {
	readonly breakLength: number;
	readonly colors: boolean;
	readonly compact: number;
	readonly depth: number;
	readonly maxArrayLength: number;
	readonly maxStringLength: number;
	readonly stylize: (text: string, style: Style) => string;
}

/** `[inspectCustom](depth, options, inspect)` replaces the formatting of an object */
export type InspectCustom = (depth: number, options: InspectCustomOptions, inspect: (value: unknown, options?: InspectOptions) => string) => unknown;

/** Same as nodejs `util.inspect.custom` */
export const inspectCustom: unique symbol = SymbolFor("nodejs.util.inspect.custom") as never;

type Style = "bigint" | "boolean" | "date" | "name" | "null" | "number" | "regexp" | "special" | "string" | "symbol" | "undefined";
type Key = string | symbol;
type Formatter = (ctx: Context, recurseTimes: number) => string[];
type PromiseState = ReturnType<typeof types.getPromiseInternal>;

interface Context {
	readonly breakLength: number;
	readonly colors: boolean;
	readonly compact: number;
	readonly depth: number;
	readonly maxArrayLength: number;
	readonly maxStringLength: number;
	/** Objects currently being formatted, outermost first */
	readonly seen: object[];
	/** Reference numbers of objects which were found to be circular */
	circular: Map<object, number> | undefined;
	circularCount: number;
	currentDepth: number;
	indentationLevel: number;
}

// `formatProperty` and `reduceToSingleString` modes
const kObjectType = 0;
const kArrayExtrasType = 1;
type ExtrasType = typeof kObjectType | typeof kArrayExtrasType;

// Strings at least this long are split on newlines when they don't fit
const kMinLineWidth = 16;
const kStackOverflowMessage = "Maximum call stack size exceeded";

// [ open, close ] SGR parameters
const styles: Record<Style, readonly [ number, number ] | undefined> = {
	bigint: [ 33, 39 ],
	boolean: [ 33, 39 ],
	date: [ 35, 39 ],
	name: undefined,
	null: [ 1, 22 ],
	number: [ 33, 39 ],
	regexp: [ 31, 39 ],
	special: [ 36, 39 ],
	string: [ 32, 39 ],
	symbol: [ 32, 39 ],
	undefined: [ 90, 39 ],
};

const kLowerHex = "0123456789abcdef";
const kUpperHex = "0123456789ABCDEF";

function hex(value: number, digits: number, table: string): string {
	let result = "";
	for (let ii = digits - 1; ii >= 0; --ii) {
		result += table[(value >> (ii * 4)) & 0xf]!;
	}
	return result;
}

function stylize(ctx: Context, text: string, style: Style): string {
	const codes = ctx.colors ? styles[style] : undefined;
	return codes === undefined ? text : `\u001b[${codes[0]}m${text}\u001b[${codes[1]}m`;
}

/** Length of `text` as displayed, without color escapes */
function displayLength(ctx: Context, text: string): number {
	if (!ctx.colors) {
		return text.length;
	}
	let length = 0;
	for (let ii = 0; ii < text.length; ++ii) {
		if (StringCharCodeAt(text, ii) === 0x1b && StringCharCodeAt(text, ii + 1) === 0x5b) {
			// Skip to the final byte of the control sequence
			for (ii += 2; ii < text.length; ++ii) {
				const code = StringCharCodeAt(text, ii);
				if (code >= 0x40 && code <= 0x7e) {
					break;
				}
			}
		} else {
			++length;
		}
	}
	return length;
}

/** Prefixes each line after the first with `indentation` */
function indentLines(text: string, indentation: string): string {
	if (indentation === "") {
		return text;
	}
	let result = "";
	let start = 0;
	for (let ii = 0; ii < text.length; ++ii) {
		if (StringCharCodeAt(text, ii) === 0x0a) {
			result += `${StringSlice(text, start, ii + 1)}${indentation}`;
			start = ii + 1;
		}
	}
	return result + StringSlice(text, start);
}

// Property access, without invoking traps or getters
/** The value of a data property found on `object` or its prototype chain. Accessors are not invoked. */
function getDataProperty(object: object, key: PropertyKey): unknown {
	let current: object | null = object;
	while (current !== null && getProxyDetails(current) === undefined) {
		const property = ObjectGetOwnPropertyDescriptor(current, key);
		if (property !== undefined) {
			return property.value;
		}
		current = ObjectGetPrototypeOf(current) as object | null;
	}
	return undefined;
}

function getOwnDataProperty(object: object, key: PropertyKey): unknown {
	return ObjectGetOwnPropertyDescriptor(object, key)?.value;
}

/** `true` when `check`, an intrinsic which throws for other receivers, accepts `value` */
function isBranded<Subject>(check: (subject: Subject) => unknown, value: unknown): value is Subject {
	try {
		check(value as Subject);
		return true;
	} catch {
		return false;
	}
}

// Character loops rather than regular expressions, which benchmarked about 2x slower
// https://tc39.es/ecma262/#array-index
function isArrayIndex(key: Key): key is string {
	if (typeof key !== "string" || key.length === 0 || key.length > 10) {
		return false;
	}
	for (let ii = 0; ii < key.length; ++ii) {
		const code = StringCharCodeAt(key, ii);
		if (code < 0x30 || code > 0x39 || (code === 0x30 && ii === 0 && key.length > 1)) {
			return false;
		}
	}
	return Number(key) < 2 ** 32 - 1;
}

/** Keys which are printed bare, without quotes */
function isIdentifier(key: string): boolean {
	if (key.length === 0) {
		return false;
	}
	for (let ii = 0; ii < key.length; ++ii) {
		const code = StringCharCodeAt(key, ii);
		const isLetter = (code >= 0x41 && code <= 0x5a) || (code >= 0x61 && code <= 0x7a) || code === 0x5f;
		if (!isLetter && (ii === 0 || code < 0x30 || code > 0x39)) {
			return false;
		}
	}
	return true;
}

function isStackOverflow(error: unknown): boolean {
	return (
		typeof error === "object" && error !== null &&
		ObjectGetPrototypeOf(error) === RangeErrorPrototype &&
		getOwnDataProperty(error, "message") === kStackOverflowMessage
	);
}

/** Own enumerable keys */
function getKeys(object: object): Key[] {
	const keys: Key[] = [];
	const ownKeys = ReflectOwnKeys(object);
	for (let ii = 0; ii < ownKeys.length; ++ii) {
		const key = ownKeys[ii]!;
		if (ObjectGetOwnPropertyDescriptor(object, key)?.enumerable) {
			ArrayPush(keys, key);
		}
	}
	return keys;
}

function removeKey(keys: Key[], key: Key): Key[] {
	const result: Key[] = [];
	for (let ii = 0; ii < keys.length; ++ii) {
		if (keys[ii] !== key) {
			ArrayPush(result, keys[ii]!);
		}
	}
	return result;
}

/** Name of the nearest constructor on the prototype chain, or `null` for a null-prototype object */
function getConstructorName(object: object): string | null {
	let current: object | null = object;
	while (current !== null) {
		if (getProxyDetails(current) !== undefined) {
			return "Object";
		}
		const constructor: unknown = ObjectGetOwnPropertyDescriptor(current, "constructor")?.value;
		if (typeof constructor === "function" && getProxyDetails(constructor) === undefined) {
			const name = getOwnDataProperty(constructor, "name");
			if (typeof name === "string" && name !== "" && getOwnDataProperty(constructor, "prototype") === current) {
				return name;
			}
		}
		const prototype = ObjectGetPrototypeOf(current) as object | null;
		if (prototype === null && current === object) {
			return null;
		}
		current = prototype;
	}
	return "Object";
}

function getPrefix(constructor: string | null, tag: string, fallback: string, size = ""): string {
	if (constructor === null) {
		if (tag !== "" && fallback !== tag) {
			return `[${fallback}${size}: null prototype] [${tag}] `;
		}
		return `[${fallback}${size}: null prototype] `;
	}
	if (tag !== "" && constructor !== tag) {
		return `${constructor}${size} [${tag}] `;
	}
	return `${constructor}${size} `;
}

// Primitives
function formatNumber(ctx: Context, value: number): string {
	return stylize(ctx, value === 0 && 1 / value < 0 ? "-0" : `${value}`, "number");
}

function formatBigInt(ctx: Context, value: bigint): string {
	return stylize(ctx, `${value}n`, "bigint");
}

function escapeCharacter(code: number): string {
	switch (code) {
		case 0x08: return "\\b";
		case 0x09: return "\\t";
		case 0x0a: return "\\n";
		case 0x0c: return "\\f";
		case 0x0d: return "\\r";
		case 0x5c: return "\\\\";
		default: return `\\x${hex(code, 2, kUpperHex)}`;
	}
}

/** Quotes and escapes a string, preferring single quotes, then double quotes, then backticks */
function quoteString(text: string): string {
	let quote = 0x27;
	if (StringIncludes(text, "'")) {
		if (!StringIncludes(text, "\"")) {
			quote = 0x22;
		} else if (!StringIncludes(text, "`") && !StringIncludes(text, "${")) {
			quote = 0x60;
		}
	}
	let result = "";
	let start = 0;
	for (let ii = 0; ii < text.length; ++ii) {
		const code = StringCharCodeAt(text, ii);
		let escaped: string;
		if (code < 0x20 || code === 0x5c || (code >= 0x7f && code <= 0x9f)) {
			escaped = escapeCharacter(code);
		} else if (code === quote) {
			escaped = `\\${StringFromCharCode(code)}`;
		} else if (code >= 0xd800 && code <= 0xdfff) {
			if (code <= 0xdbff) {
				const next = StringCharCodeAt(text, ii + 1);
				if (next >= 0xdc00 && next <= 0xdfff) {
					++ii;
					continue;
				}
			}
			escaped = `\\u${NumberToString(code, 16)}`;
		} else {
			continue;
		}
		result += `${StringSlice(text, start, ii)}${escaped}`;
		start = ii + 1;
	}
	const quoteCharacter = StringFromCharCode(quote);
	return `${quoteCharacter}${result}${StringSlice(text, start)}${quoteCharacter}`;
}

function formatString(ctx: Context, value: string): string {
	let text = value;
	let trailer = "";
	if (text.length > ctx.maxStringLength) {
		const remaining = text.length - ctx.maxStringLength;
		text = StringSlice(text, 0, ctx.maxStringLength);
		trailer = `... ${remaining} more character${remaining > 1 ? "s" : ""}`;
	}
	// Long strings are split into one quoted string per line
	if (text.length > kMinLineWidth && text.length > ctx.breakLength - ctx.indentationLevel - 4) {
		const lines: string[] = [];
		let start = 0;
		for (let ii = 0; ii < text.length - 1; ++ii) {
			if (StringCharCodeAt(text, ii) === 0x0a) {
				ArrayPush(lines, stylize(ctx, quoteString(StringSlice(text, start, ii + 1)), "string"));
				start = ii + 1;
			}
		}
		if (lines.length > 0) {
			ArrayPush(lines, stylize(ctx, quoteString(StringSlice(text, start)), "string"));
			return ArrayJoin(lines, ` +\n${StringRepeat(" ", ctx.indentationLevel + 2)}`) + trailer;
		}
	}
	return stylize(ctx, quoteString(text), "string") + trailer;
}

function formatPrimitive(ctx: Context, value: unknown): string {
	switch (typeof value) {
		case "bigint": return formatBigInt(ctx, value);
		case "boolean": return stylize(ctx, value ? "true" : "false", "boolean");
		case "number": return formatNumber(ctx, value);
		case "string": return formatString(ctx, value);
		case "symbol": return stylize(ctx, SymbolToString(value), "symbol");
		case "undefined": return stylize(ctx, "undefined", "undefined");
		case "function":
		case "object": return stylize(ctx, "null", "null");
	}
}

function formatKey(ctx: Context, key: Key, enumerable: boolean): string {
	const name = function() {
		if (typeof key === "symbol") {
			return stylize(ctx, SymbolToString(key), "symbol");
		} else if (key === "__proto__") {
			return "['__proto__']";
		} else if (isIdentifier(key)) {
			return stylize(ctx, key, "name");
		} else {
			return stylize(ctx, quoteString(key), "string");
		}
	}();
	return enumerable ? name : `[${name}]`;
}

function formatProperty(ctx: Context, object: object, recurseTimes: number, key: Key | number, type: ExtrasType): string {
	const property = ObjectGetOwnPropertyDescriptor(object, key);
	let text: string;
	if (property === undefined) {
		text = stylize(ctx, "undefined", "undefined");
	} else if (property.get !== undefined) {
		text = stylize(ctx, property.set === undefined ? "[Getter]" : "[Getter/Setter]", "special");
	} else if (property.set === undefined) {
		// A data property, or an accessor with neither function
		ctx.indentationLevel += 2;
		text = formatValue(ctx, property.value, recurseTimes);
		ctx.indentationLevel -= 2;
	} else {
		text = stylize(ctx, "[Setter]", "special");
	}
	if (type === kArrayExtrasType) {
		return text;
	}
	return `${formatKey(ctx, typeof key === "number" ? `${key}` : key, property?.enumerable ?? true)}: ${text}`;
}

function formatValue(ctx: Context, value: unknown, recurseTimes: number): string {
	if ((typeof value !== "object" && typeof value !== "function") || value === null) {
		return formatPrimitive(ctx, value);
	}

	// A proxy is formatted as its target, without running any traps
	let target: object = value;
	let proxies = 0;
	for (let details = getProxyDetails(target); details !== undefined; details = getProxyDetails(target)) {
		if (details[0] === null) {
			return wrapProxies(ctx, stylize(ctx, "<Revoked Proxy>", "special"), proxies);
		}
		target = details[0];
		++proxies;
	}
	return wrapProxies(ctx, formatTarget(ctx, value, target, recurseTimes), proxies);
}

function wrapProxies(ctx: Context, text: string, proxies: number): string {
	let result = text;
	for (let ii = 0; ii < proxies; ++ii) {
		result = `${stylize(ctx, "Proxy(", "special")}${result}${stylize(ctx, ")", "special")}`;
	}
	return result;
}

/** Formats `target`, which is `value` or the innermost target of the proxy `value` */
function formatTarget(ctx: Context, value: object, target: object, recurseTimes: number): string {

	// `[inspectCustom]`, except on prototypes, which are probably the class that defines it
	const custom = getDataProperty(target, inspectCustom);
	if (typeof custom === "function") {
		const constructor = getOwnDataProperty(target, "constructor");
		const isPrototype = typeof constructor === "function" && getOwnDataProperty(constructor, "prototype") === target;
		if (!isPrototype) {
			const depth = ctx.depth - recurseTimes;
			const options: InspectCustomOptions = {
				breakLength: ctx.breakLength,
				colors: ctx.colors,
				compact: ctx.compact,
				depth,
				maxArrayLength: ctx.maxArrayLength,
				maxStringLength: ctx.maxStringLength,
				stylize: (text, style) => stylize(ctx, text, style),
			};
			const result = ReflectApply(custom as InspectCustom, value, [ depth, options, inspect ]);
			if (result !== value) {
				if (typeof result === "string") {
					return indentLines(result, StringRepeat(" ", ctx.indentationLevel));
				}
				return formatValue(ctx, result, recurseTimes);
			}
		}
	}

	if (ArrayIncludes(ctx.seen, target)) {
		ctx.circular ??= new Map();
		let index = MapGet(ctx.circular, target);
		if (index === undefined) {
			index = ++ctx.circularCount;
			MapSet(ctx.circular, target, index);
		}
		return stylize(ctx, `[Circular *${index}]`, "special");
	}

	return formatRaw(ctx, target, recurseTimes);
}

function formatRaw(ctx: Context, value: object, recurseTimes: number): string {
	const constructor = getConstructorName(value);
	// The tag is only listed when it's not an own enumerable property, which is listed anyway
	let tag = getDataProperty(value, SymbolToStringTag);
	if (typeof tag !== "string" || (tag !== "" && ObjectGetOwnPropertyDescriptor(value, SymbolToStringTag)?.enumerable)) {
		tag = "";
	}
	const stringTag = tag as string;

	let base = "";
	let braces: [ string, string ] = [ "{", "}" ];
	let fallback = "Object";
	let formatter: Formatter = () => [];
	let extrasType: ExtrasType = kObjectType;
	let keys: Key[];

	const typedArrayName = TypedArrayToStringTag(value);
	const entries = typedArrayName === undefined ? previewEntries(value) : undefined;
	if (ArrayIsArray(value)) {
		keys = getOwnNonIndexProperties(value);
		const prefix = constructor !== "Array" || stringTag !== "" ? getPrefix(constructor, stringTag, "Array", `(${value.length})`) : "";
		braces = [ `${prefix}[`, "]" ];
		if (value.length === 0 && keys.length === 0) {
			return `${braces[0]}]`;
		}
		fallback = "Array";
		extrasType = kArrayExtrasType;
		formatter = (ctx, recurseTimes) => formatArray(ctx, value, recurseTimes);
	} else if (typedArrayName !== undefined) {
		keys = getOwnNonIndexProperties(value);
		const length = TypedArrayLength(value as TypedArray);
		braces = [ `${getPrefix(constructor, stringTag, typedArrayName, `(${length})`)}[`, "]" ];
		if (length === 0 && keys.length === 0) {
			return `${braces[0]}]`;
		}
		fallback = typedArrayName;
		extrasType = kArrayExtrasType;
		formatter = ctx => formatTypedArray(ctx, value as ArrayLike<number | bigint>, length);
	} else if (entries) {
		keys = getKeys(value);
		const list = entries[0];
		const isKeyValue = entries[1];
		if (isBranded(MapSize, value)) {
			const prefix = getPrefix(constructor, stringTag, "Map", `(${list.length / 2})`);
			if (list.length === 0 && keys.length === 0) {
				return `${prefix}{}`;
			}
			braces = [ `${prefix}{`, "}" ];
			formatter = (ctx, recurseTimes) => formatMap(ctx, list, recurseTimes);
		} else if (isBranded(SetSize, value)) {
			const prefix = getPrefix(constructor, stringTag, "Set", `(${list.length})`);
			if (list.length === 0 && keys.length === 0) {
				return `${prefix}{}`;
			}
			braces = [ `${prefix}{`, "}" ];
			formatter = (ctx, recurseTimes) => formatSet(ctx, list, recurseTimes);
		} else if (
			isBranded((weakMap: WeakMap<WeakKey, unknown>) => WeakMapHas(weakMap, {}), value) ||
			isBranded((weakSet: WeakSet<WeakKey>) => WeakSetHas(weakSet, {}), value)
		) {
			const type = isKeyValue ? "WeakMap" : "WeakSet";
			braces = [ `${getPrefix(constructor, stringTag, type)}{`, "}" ];
			formatter = ctx => [ stylize(ctx, "<items unknown>", "special") ];
		} else {
			// Map or Set iterator
			const type = ObjectGetPrototypeOf(value) === MapIteratorPrototype ? "Map" : "Set";
			const iteratorTag = stringTag === `${type} Iterator` || stringTag === "" ? "" : `${stringTag}] [`;
			braces = [ `[${iteratorTag}${type} ${isKeyValue ? "Entries" : "Iterator"}] {`, "}" ];
			formatter = (ctx, recurseTimes) => formatIterator(ctx, list, isKeyValue, recurseTimes);
		}
	} else {
		keys = getKeys(value);
		if (constructor === "Object") {
			if (stringTag !== "") {
				braces[0] = `${getPrefix(constructor, stringTag, "Object")}{`;
			}
			if (keys.length === 0) {
				return `${braces[0]}}`;
			}
		} else if (typeof value === "function") {
			base = getFunctionBase(value as (...args: never[]) => unknown, constructor, stringTag);
			if (keys.length === 0) {
				return stylize(ctx, base, "special");
			}
		} else if (value !== RegExpPrototype && isBranded(RegExpSource, value)) {
			base = `/${RegExpSource(value)}/${RegExpFlags(value)}`;
			const prefix = getPrefix(constructor, stringTag, "RegExp");
			if (prefix !== "RegExp ") {
				base = `${prefix}${base}`;
			}
			if (keys.length === 0) {
				return stylize(ctx, base, "regexp");
			}
		} else if (isBranded(DateGetTime, value)) {
			base = NumberIsNaN(DateGetTime(value)) ? "Invalid Date" : DateToISOString(value);
			const prefix = getPrefix(constructor, stringTag, "Date");
			if (prefix !== "Date ") {
				base = `${prefix}${base}`;
			}
			if (keys.length === 0) {
				return stylize(ctx, base, "date");
			}
		} else if (ErrorIsError(value)) {
			const error = formatError(ctx, value, keys);
			base = error.base;
			keys = error.keys;
			if (keys.length === 0) {
				return base;
			}
		} else if (isBranded(ArrayBufferByteLength, value) || isBranded(SharedArrayBufferByteLength, value)) {
			const type = isBranded(ArrayBufferByteLength, value) ? "ArrayBuffer" : "SharedArrayBuffer";
			braces[0] = `${getPrefix(constructor, stringTag, type)}{`;
			formatter = ctx => formatArrayBuffer(ctx, value, type);
		} else if (isBranded(getPromiseInternal as (value: unknown) => unknown, value)) {
			const state = getPromiseInternal(value as Promise<unknown>);
			braces[0] = `${getPrefix(constructor, stringTag, "Promise")}{`;
			formatter = (ctx, recurseTimes) => formatPromise(ctx, state, recurseTimes);
		} else {
			const boxed = getBoxedBase(ctx, value, keys, constructor, stringTag);
			if (boxed === undefined) {
				const prefix = getPrefix(constructor, stringTag, "Object");
				if (keys.length === 0) {
					return `${prefix}{}`;
				}
				braces[0] = `${prefix}{`;
			} else {
				base = boxed.base;
				keys = boxed.keys;
				if (keys.length === 0) {
					return stylize(ctx, base, boxed.style);
				}
			}
		}
	}

	if (recurseTimes > ctx.depth) {
		const name = StringSlice(getPrefix(constructor, stringTag, fallback), 0, -1);
		return stylize(ctx, constructor === null ? name : `[${name}]`, "special");
	}
	const nextRecurseTimes = recurseTimes + 1;
	const indentationLevel = ctx.indentationLevel;
	ArrayPush(ctx.seen, value);
	ctx.currentDepth = nextRecurseTimes;
	let output: string[];
	try {
		output = formatter(ctx, nextRecurseTimes);
		for (let ii = 0; ii < keys.length; ++ii) {
			ArrayPush(output, formatProperty(ctx, value, nextRecurseTimes, keys[ii]!, kObjectType));
		}
	} catch (error) {
		if (isStackOverflow(error)) {
			ArrayPop(ctx.seen);
			ctx.indentationLevel = indentationLevel;
			const name = StringSlice(getPrefix(constructor, stringTag, fallback), 0, -1);
			return stylize(ctx, `[${name}: Inspection interrupted prematurely. ${kStackOverflowMessage}.]`, "special");
		}
		throw error;
	}
	if (ctx.circular !== undefined) {
		const index = MapGet(ctx.circular, value);
		if (index !== undefined) {
			const reference = stylize(ctx, `<ref *${index}>`, "special");
			base = base === "" ? reference : `${reference} ${base}`;
		}
	}
	ArrayPop(ctx.seen);
	return reduceToSingleString(ctx, output, base, braces, extrasType, nextRecurseTimes, value);
}

function formatFunctionName(value: object | null): string {
	if (value === null || getProxyDetails(value) !== undefined) {
		return "";
	}
	const name = getOwnDataProperty(value, "name");
	return typeof name === "string" ? name : "";
}

function getFunctionBase(value: (...args: never[]) => unknown, constructor: string | null, tag: string): string {
	const source = FunctionToString(value);
	if (StringSlice(source, 0, 5) === "class" && !isIdentifier(`x${StringSlice(source, 5, 6)}`)) {
		const name = formatFunctionName(value);
		let base = `class ${name === "" ? "(anonymous)" : name}`;
		if (constructor !== "Function" && constructor !== null) {
			base += ` [${constructor}]`;
		}
		if (tag !== "" && constructor !== tag) {
			base += ` [${tag}]`;
		}
		if (constructor === null) {
			base += " extends [null prototype]";
		} else {
			const superName = formatFunctionName(ObjectGetPrototypeOf(value) as object | null);
			if (superName !== "") {
				base += ` extends ${superName}`;
			}
		}
		return `[${base}]`;
	}
	const type = function() {
		switch (ObjectGetPrototypeOf(value)) {
			case AsyncFunctionPrototype: return "AsyncFunction";
			case AsyncGeneratorFunctionPrototype: return "AsyncGeneratorFunction";
			case GeneratorFunctionPrototype: return "GeneratorFunction";
			default: return "Function";
		}
	}();
	const name = formatFunctionName(value);
	let base = `[${type}`;
	if (constructor === null) {
		base += " (null prototype)";
	}
	base += name === "" ? " (anonymous)" : `: ${name}`;
	base += "]";
	if (constructor !== type && constructor !== null) {
		base += ` ${constructor}`;
	}
	if (tag !== "" && constructor !== tag) {
		base += ` [${tag}]`;
	}
	return base;
}

function formatError(ctx: Context, error: object, keys: Key[]): { base: string; keys: Key[] } {
	let stack: unknown;
	try {
		stack = (error as { stack?: unknown }).stack;
	} catch {}
	let base: string;
	if (typeof stack === "string" && stack !== "") {
		base = stack;
	} else {
		const name = getDataProperty(error, "name");
		const message = getDataProperty(error, "message");
		const nameString = typeof name === "string" ? name : "Error";
		const messageString = typeof message === "string" ? message : "";
		base = nameString === "" ? messageString : messageString === "" ? nameString : `${nameString}: ${messageString}`;
	}
	// Wrap the error in brackets when it has no stack trace
	if (!StringIncludes(base, "\n    at")) {
		base = `[${base}]`;
	}
	base = indentLines(base, StringRepeat(" ", ctx.indentationLevel));
	// Own properties already shown in the stack aren't repeated
	let result = keys;
	const duplicates = [ "name", "message", "stack" ];
	for (let ii = 0; ii < duplicates.length; ++ii) {
		const key = duplicates[ii]!;
		const property = getOwnDataProperty(error, key);
		if (typeof property === "string" && StringIncludes(base, property)) {
			result = removeKey(result, key);
		}
	}
	if (ObjectHasOwn(error, "cause") && !ArrayIncludes(result, "cause")) {
		ArrayPush(result, "cause");
	}
	if (ArrayIsArray(getOwnDataProperty(error, "errors")) && !ArrayIncludes(result, "errors")) {
		ArrayPush(result, "errors");
	}
	return { base, keys: result };
}

function getBoxedBase(
	ctx: Context,
	value: object,
	keys: Key[],
	constructor: string | null,
	tag: string,
): { base: string; keys: Key[]; style: Style } | undefined {
	let type: string;
	let primitive: unknown;
	let style: Style;
	let boxedKeys = keys;
	if (isBranded(NumberValueOf, value)) {
		type = "Number";
		style = "number";
		primitive = NumberValueOf(value);
	} else if (isBranded(StringValueOf, value)) {
		type = "String";
		style = "string";
		primitive = StringValueOf(value);
		boxedKeys = [];
		for (let ii = 0; ii < keys.length; ++ii) {
			if (!isArrayIndex(keys[ii]!)) {
				ArrayPush(boxedKeys, keys[ii]!);
			}
		}
	} else if (isBranded(BooleanValueOf, value)) {
		type = "Boolean";
		style = "boolean";
		primitive = BooleanValueOf(value);
	} else if (isBranded(BigIntValueOf, value)) {
		type = "BigInt";
		style = "bigint";
		primitive = BigIntValueOf(value);
	} else if (isBranded(SymbolValueOf, value)) {
		type = "Symbol";
		style = "symbol";
		primitive = SymbolValueOf(value);
	} else {
		return undefined;
	}
	let base = `[${type}`;
	if (type !== constructor) {
		base += constructor === null ? " (null prototype)" : ` (${constructor})`;
	}
	const plain: Context = { ...ctx, colors: false };
	base += `: ${formatPrimitive(plain, primitive)}]`;
	if (tag !== "" && tag !== constructor) {
		base += ` [${tag}]`;
	}
	return { base, keys: boxedKeys, style };
}

function remainingText(remaining: number): string {
	return `... ${remaining} more item${remaining > 1 ? "s" : ""}`;
}

function formatHoles(ctx: Context, count: number): string {
	return stylize(ctx, `<${count} empty item${count > 1 ? "s" : ""}>`, "undefined");
}

function formatArray(ctx: Context, value: readonly unknown[], recurseTimes: number): string[] {
	const length = value.length;
	const output: string[] = [];
	for (let index = 0; index < length; ++index) {
		if (output.length >= ctx.maxArrayLength) {
			ArrayPush(output, remainingText(length - index));
			return output;
		}
		if (!ObjectHasOwn(value, index)) {
			return formatSparseArray(ctx, value, recurseTimes, output, index);
		}
		ArrayPush(output, formatProperty(ctx, value, recurseTimes, index, kArrayExtrasType));
	}
	return output;
}

/** Continues `formatArray` from the first hole, by iterating the keys which are present */
function formatSparseArray(ctx: Context, value: readonly unknown[], recurseTimes: number, output: string[], first: number): string[] {
	const length = value.length;
	const keys = ReflectOwnKeys(value);
	let index = first;
	for (let ii = 0; ii < keys.length && output.length < ctx.maxArrayLength; ++ii) {
		const key = keys[ii]!;
		if (!isArrayIndex(key)) {
			break;
		}
		const keyIndex = Number(key);
		if (keyIndex < index) {
			continue;
		}
		if (keyIndex > index) {
			ArrayPush(output, formatHoles(ctx, keyIndex - index));
			index = keyIndex;
			if (output.length >= ctx.maxArrayLength) {
				break;
			}
		}
		ArrayPush(output, formatProperty(ctx, value, recurseTimes, key, kArrayExtrasType));
		++index;
	}
	if (index < length && output.length < ctx.maxArrayLength) {
		ArrayPush(output, formatHoles(ctx, length - index));
		index = length;
	}
	if (index < length) {
		ArrayPush(output, remainingText(length - index));
	}
	return output;
}

function formatTypedArray(ctx: Context, value: ArrayLike<number | bigint>, length: number): string[] {
	const count = MathMin(MathMax(0, ctx.maxArrayLength), length);
	const output: string[] = [];
	for (let ii = 0; ii < count; ++ii) {
		const element = value[ii]!;
		ArrayPush(output, typeof element === "bigint" ? formatBigInt(ctx, element) : formatNumber(ctx, element));
	}
	if (length > count) {
		ArrayPush(output, remainingText(length - count));
	}
	return output;
}

function formatArrayBuffer(ctx: Context, value: ArrayBufferLike, type: string): string[] {
	const byteLength = type === "ArrayBuffer" ? ArrayBufferByteLength(value as ArrayBuffer) : SharedArrayBufferByteLength(value as SharedArrayBuffer);
	let bytes: Uint8Array;
	try {
		bytes = new Uint8Array(value);
	} catch {
		return [ stylize(ctx, "(detached)", "special") ];
	}
	const count = MathMin(MathMax(0, ctx.maxArrayLength), byteLength);
	let contents = "";
	for (let ii = 0; ii < count; ++ii) {
		contents += ii === 0 ? hex(bytes[ii]!, 2, kLowerHex) : ` ${hex(bytes[ii]!, 2, kLowerHex)}`;
	}
	if (byteLength > count) {
		contents += ` ... ${byteLength - count} more byte${byteLength - count > 1 ? "s" : ""}`;
	}
	return [
		`${stylize(ctx, "[Uint8Contents]", "special")}: <${contents}>`,
		`${stylize(ctx, "[byteLength]", "string")}: ${formatNumber(ctx, byteLength)}`,
	];
}

function formatSet(ctx: Context, list: readonly unknown[], recurseTimes: number): string[] {
	const count = MathMin(MathMax(0, ctx.maxArrayLength), list.length);
	const output: string[] = [];
	ctx.indentationLevel += 2;
	for (let ii = 0; ii < count; ++ii) {
		ArrayPush(output, formatValue(ctx, list[ii], recurseTimes));
	}
	ctx.indentationLevel -= 2;
	if (list.length > count) {
		ArrayPush(output, remainingText(list.length - count));
	}
	return output;
}

function formatMap(ctx: Context, list: readonly unknown[], recurseTimes: number): string[] {
	const size = list.length / 2;
	const count = MathMin(MathMax(0, ctx.maxArrayLength), size);
	const output: string[] = [];
	ctx.indentationLevel += 2;
	for (let ii = 0; ii < count; ++ii) {
		const key = formatValue(ctx, list[ii * 2], recurseTimes);
		const value = formatValue(ctx, list[ii * 2 + 1], recurseTimes);
		ArrayPush(output, `${key} => ${value}`);
	}
	ctx.indentationLevel -= 2;
	if (size > count) {
		ArrayPush(output, remainingText(size - count));
	}
	return output;
}

function formatIterator(ctx: Context, list: readonly unknown[], isKeyValue: boolean, recurseTimes: number): string[] {
	if (!isKeyValue) {
		return formatSet(ctx, list, recurseTimes);
	}
	const size = list.length / 2;
	const count = MathMin(MathMax(0, ctx.maxArrayLength), size);
	const output: string[] = [];
	ctx.indentationLevel += 2;
	for (let ii = 0; ii < count; ++ii) {
		const entry = [ formatValue(ctx, list[ii * 2], recurseTimes), formatValue(ctx, list[ii * 2 + 1], recurseTimes) ];
		ArrayPush(output, reduceToSingleString(ctx, entry, "", [ "[", "]" ], kArrayExtrasType, recurseTimes, undefined));
	}
	ctx.indentationLevel -= 2;
	if (size > count) {
		ArrayPush(output, remainingText(size - count));
	}
	return output;
}

function formatPromise(ctx: Context, internal: PromiseState, recurseTimes: number): string[] {
	if (internal === undefined) {
		return [ stylize(ctx, "<pending>", "special") ];
	}
	ctx.indentationLevel += 2;
	const text = formatValue(ctx, internal[1], recurseTimes);
	ctx.indentationLevel -= 2;
	return [ internal[0] ? text : `${stylize(ctx, "<rejected>", "special")} ${text}` ];
}

// Arranges array entries into columns, when there are many short ones
function groupArrayElements(ctx: Context, output: string[], value: object | undefined): string[] {
	let totalLength = 0;
	let maxLength = 0;
	let outputLength = output.length;
	if (ctx.maxArrayLength < output.length) {
		// The "... more items" entry is not grouped
		--outputLength;
	}
	// One for the space and one for the separator
	const separatorSpace = 2;
	const dataLength: number[] = [];
	for (let ii = 0; ii < outputLength; ++ii) {
		const length = displayLength(ctx, output[ii]!);
		ArrayPush(dataLength, length);
		totalLength += length + separatorSpace;
		if (maxLength < length) {
			maxLength = length;
		}
	}
	const actualMax = maxLength + separatorSpace;
	// At least three entries must fit next to each other, and a single entry must not be much longer
	// than the rest
	if (actualMax * 3 + ctx.indentationLevel < ctx.breakLength && (totalLength / actualMax > 5 || maxLength <= 6)) {
		// Characters are about 2.5 times as high as they are wide, and the goal is a square
		const approxCharHeights = 2.5;
		const averageBias = MathSqrt(actualMax - totalLength / output.length);
		const biasedMax = MathMax(actualMax - 3 - averageBias, 1);
		const columns = MathMin(
			MathRound(MathSqrt(approxCharHeights * biasedMax * outputLength) / biasedMax),
			MathFloor((ctx.breakLength - ctx.indentationLevel) / actualMax),
			ctx.compact * 4,
			15,
		);
		if (columns <= 1) {
			return output;
		}
		const maxLineLength: number[] = [];
		for (let ii = 0; ii < columns; ++ii) {
			let lineLength = 0;
			for (let jj = ii; jj < outputLength; jj += columns) {
				if (dataLength[jj]! > lineLength) {
					lineLength = dataLength[jj]!;
				}
			}
			ArrayPush(maxLineLength, lineLength + separatorSpace);
		}
		// Numbers are aligned to the right
		let padStart = value !== undefined;
		if (value !== undefined) {
			for (let ii = 0; ii < outputLength; ++ii) {
				const element = getOwnDataProperty(value, ii);
				if (typeof element !== "number" && typeof element !== "bigint") {
					padStart = false;
					break;
				}
			}
		}
		const grouped: string[] = [];
		for (let ii = 0; ii < outputLength; ii += columns) {
			const max = MathMin(ii + columns, outputLength);
			let line = "";
			let jj = ii;
			for (; jj < max - 1; ++jj) {
				// Color codes take no space
				const padding = maxLineLength[jj - ii]! + output[jj]!.length - dataLength[jj]!;
				line += padStart
					? StringPadStart(`${output[jj]}, `, padding, " ")
					: StringPadEnd(`${output[jj]}, `, padding, " ");
			}
			if (padStart) {
				const padding = maxLineLength[jj - ii]! + output[jj]!.length - dataLength[jj]! - separatorSpace;
				line += StringPadStart(output[jj]!, padding, " ");
			} else {
				line += output[jj]!;
			}
			ArrayPush(grouped, line);
		}
		if (outputLength < output.length) {
			ArrayPush(grouped, output[outputLength]!);
		}
		return grouped;
	}
	return output;
}

function isBelowBreakLength(ctx: Context, output: readonly string[], start: number, base: string): boolean {
	let totalLength = output.length + start;
	if (totalLength + output.length > ctx.breakLength) {
		return false;
	}
	for (let ii = 0; ii < output.length; ++ii) {
		totalLength += displayLength(ctx, output[ii]!);
		if (totalLength > ctx.breakLength) {
			return false;
		}
	}
	return base === "" || !StringIncludes(base, "\n");
}

function reduceToSingleString(
	ctx: Context,
	output: string[],
	base: string,
	braces: readonly [ string, string ],
	extrasType: ExtrasType,
	recurseTimes: number,
	value: object | undefined,
): string {
	const entries = output.length;
	let lines = output;
	if (extrasType === kArrayExtrasType && entries > 6) {
		lines = groupArrayElements(ctx, output, value);
	}
	// Up to `compact` inner levels are combined on a single line, if they fit
	if (ctx.currentDepth - recurseTimes < ctx.compact && entries === lines.length) {
		const start = lines.length + ctx.indentationLevel + braces[0].length + base.length + 10;
		if (isBelowBreakLength(ctx, lines, start, base)) {
			const joined = ArrayJoin(lines, ", ");
			if (!StringIncludes(joined, "\n")) {
				return `${base === "" ? "" : `${base} `}${braces[0]} ${joined} ${braces[1]}`;
			}
		}
	}
	const indentation = `\n${StringRepeat(" ", ctx.indentationLevel)}`;
	return `${base === "" ? "" : `${base} `}${braces[0]}${indentation}  ${ArrayJoin(lines, `,${indentation}  `)}${indentation}${braces[1]}`;
}

function makeContext(options: InspectOptions | undefined): Context {
	const depth = options?.depth;
	return {
		breakLength: options?.breakLength ?? 80,
		colors: options?.colors ?? false,
		compact: options?.compact ?? 3,
		depth: depth === null ? Infinity : depth ?? 2,
		maxArrayLength: options?.maxArrayLength ?? 100,
		maxStringLength: options?.maxStringLength ?? 10000,
		seen: [],
		circular: undefined,
		circularCount: 0,
		currentDepth: 0,
		indentationLevel: 0,
	};
}

/** Formats any value for diagnostic output, after nodejs `util.inspect` */
export function inspect(value: unknown, options?: InspectOptions): string {
	return formatValue(makeContext(options), value, 0);
}

/** `printf`-like formatting of console arguments, after nodejs `util.format` */
export function format(...args: unknown[]): string {
	return formatArguments(undefined, args);
}

/** `printf`-like formatting of console arguments, after nodejs `util.formatWithOptions` */
export function formatWithOptions(options: InspectOptions | undefined, ...args: unknown[]): string {
	return formatArguments(options, args);
}

function formatArguments(options: InspectOptions | undefined, args: readonly unknown[]): string {
	const plain = makeContext(undefined);
	const first = args[0];
	let index = 0;
	let result = "";
	let join = "";
	if (typeof first === "string") {
		if (args.length === 1) {
			return first;
		}
		let lastPosition = 0;
		for (let ii = 0; ii < first.length - 1; ++ii) {
			if (StringCharCodeAt(first, ii) !== 0x25) {
				continue;
			}
			const next = StringCharCodeAt(first, ++ii);
			if (index + 1 === args.length) {
				// No arguments left, but `%%` is still an escape
				if (next === 0x25) {
					result += StringSlice(first, lastPosition, ii);
					lastPosition = ii + 1;
				}
				continue;
			}
			let replacement: string;
			switch (next) {
				// %s: string
				case 0x73: {
					const arg = args[++index];
					if (typeof arg === "number") {
						replacement = formatNumber(plain, arg);
					} else if (typeof arg === "bigint") {
						replacement = formatBigInt(plain, arg);
					} else if ((typeof arg !== "object" && typeof arg !== "function") || arg === null) {
						replacement = String(arg);
					} else {
						replacement = inspect(arg, { ...options, colors: false, compact: 3, depth: 0 });
					}
					break;
				}
				// %j: JSON
				case 0x6a:
					replacement = formatJSON(args[++index]);
					break;
				// %d: number
				case 0x64: {
					const arg = args[++index];
					replacement = typeof arg === "bigint"
						? formatBigInt(plain, arg)
						: typeof arg === "symbol" ? "NaN" : formatNumber(plain, Number(arg));
					break;
				}
				// %O: object
				case 0x4f:
					replacement = inspect(args[++index], options);
					break;
				// %o: object, with more depth
				case 0x6f:
					replacement = inspect(args[++index], { ...options, depth: 4 });
					break;
				// %i: integer
				case 0x69: {
					const arg = args[++index];
					replacement = typeof arg === "bigint"
						? formatBigInt(plain, arg)
						: typeof arg === "symbol" ? "NaN" : formatNumber(plain, NumberParseInt(arg as string));
					break;
				}
				// %f: float
				case 0x66: {
					const arg = args[++index];
					replacement = typeof arg === "symbol" ? "NaN" : formatNumber(plain, NumberParseFloat(arg as string));
					break;
				}
				// %c: CSS, which is ignored
				case 0x63:
					++index;
					replacement = "";
					break;
				// %%: literal percent
				case 0x25:
					result += StringSlice(first, lastPosition, ii);
					lastPosition = ii + 1;
					continue;
				default:
					continue;
			}
			if (lastPosition !== ii - 1) {
				result += StringSlice(first, lastPosition, ii - 1);
			}
			result += replacement;
			lastPosition = ii + 1;
		}
		if (lastPosition !== 0) {
			++index;
			join = " ";
			if (lastPosition < first.length) {
				result += StringSlice(first, lastPosition);
			}
		}
	}
	for (; index < args.length; ++index) {
		const value = args[index];
		result += join;
		result += typeof value === "string" ? value : inspect(value, options);
		join = " ";
	}
	return result;
}

function formatJSON(value: unknown): string {
	try {
		return String(JSONStringify(value));
	} catch (error) {
		const message = typeof error === "object" && error !== null ? getOwnDataProperty(error, "message") : undefined;
		if (typeof message === "string" && StringIncludes(message, "circular")) {
			return "[Circular]";
		}
		throw error;
	}
}
