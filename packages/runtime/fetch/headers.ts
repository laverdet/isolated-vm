/* eslint-disable @typescript-eslint/prefer-for-of */
// https://fetch.spec.whatwg.org/#headers-class
import { ArrayPush, ArraySort, FunctionCall, Map, MapDelete, MapGet, MapSet, ReflectDeleteProperty, ReflectGetOwnPropertyDescriptor, ReflectOwnKeys, StringCharCodeAt, StringSlice, StringToLowerCase, SymbolIterator, SymbolToStringTag, TypeError } from "@isolated-vm/intrinsics";
import { mappedComparator, primitiveComparator } from "@isolated-vm/runtime/utility/comparator";
import { InternalParameter, coerceByteString, defineInterface, iterableFromMethod, requireArguments } from "@isolated-vm/runtime/webidl";
import { isHttpTokenCode, isHttpWhitespace } from "./http.js";

const kLineFeed = 0x0a;
const kCarriageReturn = 0x0d;

const kSetCookie = "set-cookie";

// What an iterator yields for each pair
type IteratorTransform<Type> = (name: string, value: string) => Type;
const toEntry: IteratorTransform<[ string, string ]> = (name, value) => [ name, value ];
const toKey: IteratorTransform<string> = name => name;
const toValue: IteratorTransform<string> = (name, value) => value;

/**
 * State of a `Headers`, which the owner of a guarded one shares. The list is flat: `key, value,
 * key, value, ...`, in the order the headers were added. The key is the name in lowercase, which is
 * what names are compared by.
 * @internal
 */
// https://fetch.spec.whatwg.org/#concept-header-list
export interface HeadersInternal {
	list: string[];
	/**
	 * The name of each key in the list, in the casing it was first given, for the wire. All the
	 * headers of one key share it.
	 */
	names: Map<string, string>;
	/** The list as iteration observes it, or `undefined` when the list has changed since */
	sorted: string[] | undefined;
	/** https://fetch.spec.whatwg.org/#concept-headers-guard: "immutable", as opposed to "none" */
	immutable: boolean;
}

interface HeadersIteratorInternal<Type> {
	internal: HeadersInternal;
	transform: IteratorTransform<Type>;
	index: number;
}

/** Validates a header name, and returns its key. */
// https://fetch.spec.whatwg.org/#header-name
function parseHeaderName(name: string): string {
	if (name.length === 0) {
		throw new TypeError("Invalid header name");
	}
	for (let ii = 0; ii < name.length; ++ii) {
		if (!isHttpTokenCode(StringCharCodeAt(name, ii))) {
			throw new TypeError("Invalid header name");
		}
	}
	return StringToLowerCase(name);
}

/** Validates a header value, and returns it normalized. */
// https://fetch.spec.whatwg.org/#concept-header-value-normalize
function parseHeaderValue(value: string): string {
	let start = 0;
	let end = value.length;
	while (start < end && isHttpWhitespace(StringCharCodeAt(value, start))) {
		++start;
	}
	while (end > start && isHttpWhitespace(StringCharCodeAt(value, end - 1))) {
		--end;
	}
	// https://fetch.spec.whatwg.org/#header-value
	for (let ii = start; ii < end; ++ii) {
		const code = StringCharCodeAt(value, ii);
		if (code === 0x00 || code === kLineFeed || code === kCarriageReturn) {
			throw new TypeError("Invalid header value");
		}
	}
	return StringSlice(value, start, end);
}

// Private state accessors, assigned from within the class body
let getHeadersInternal: (headers: Headers) => HeadersInternal;
let isHeaders: (value: unknown) => value is Headers;
let headersEntries: unknown;

/**
 * Converts a `HeadersInit` into a flat list of unvalidated names and values.
 * @internal
 */
// https://webidl.spec.whatwg.org/#es-union
export function convertHeadersInit(init: unknown): string[] {
	if ((typeof init !== "object" || init === null) && typeof init !== "function") {
		throw new TypeError("Provided value is not of type 'HeadersInit'");
	}
	const list: string[] = [];
	const method = (init as Record<symbol, unknown>)[SymbolIterator];
	if (method === headersEntries && isHeaders(init)) {
		// Iterating a `Headers` gives the names in lowercase, with the values of each name joined. This
		// reads its list instead, which is the same headers with the casing they were given.
		const internal = getHeadersInternal(init);
		for (let ii = 0; ii < internal.list.length; ii += 2) {
			ArrayPush(list, MapGet(internal.names, internal.list[ii]!)!, internal.list[ii + 1]!);
		}
	} else if (method == null) {
		// `{ name: 'value', ... }`
		// https://webidl.spec.whatwg.org/#es-record
		const keys = ReflectOwnKeys(init);
		for (let ii = 0; ii < keys.length; ++ii) {
			const key = keys[ii]!;
			if (ReflectGetOwnPropertyDescriptor(init, key)?.enumerable === true) {
				// A symbol key throws here
				const name = coerceByteString(key);
				ArrayPush(list, name, coerceByteString((init as Record<string, unknown>)[name]));
			}
		}
	} else {
		// `[ [ 'name', 'value' ], ... ]`
		// https://webidl.spec.whatwg.org/#es-sequence
		for (const pair of iterableFromMethod(init, method)) {
			if ((typeof pair !== "object" || pair === null) && typeof pair !== "function") {
				throw new TypeError("Provided value is not of type 'sequence'");
			}
			let count = 0;
			let name = "";
			let value = "";
			for (const item of pair as Iterable<unknown>) {
				switch (count++) {
					case 0: name = coerceByteString(item); break;
					case 1: value = coerceByteString(item); break;
					default: throw new TypeError("Each header must be an iterable [name, value] tuple");
				}
			}
			if (count !== 2) {
				throw new TypeError("Each header must be an iterable [name, value] tuple");
			}
			ArrayPush(list, name, value);
		}
	}
	return list;
}

const compareNames = mappedComparator(primitiveComparator, (pair: readonly [ string, string ]) => pair[0]);

/** The list sorted by name, with the values of each name but `set-cookie` joined. */
// https://fetch.spec.whatwg.org/#concept-header-list-sort-and-combine
function sortAndCombine(internal: HeadersInternal): string[] {
	if (internal.sorted !== undefined) {
		return internal.sorted;
	}
	const { list } = internal;
	const pairs: [ string, string ][] = [];
	for (let ii = 0; ii < list.length; ii += 2) {
		ArrayPush(pairs, [ list[ii]!, list[ii + 1]! ]);
	}
	// Stable, so the values of one name stay in order
	ArraySort(pairs, compareNames);
	const sorted: string[] = [];
	for (let ii = 0; ii < pairs.length; ++ii) {
		const name = pairs[ii]![0];
		const value = pairs[ii]![1];
		const last = sorted.length - 2;
		if (last >= 0 && sorted[last] === name && name !== kSetCookie) {
			sorted[last + 1] = `${sorted[last + 1]!}, ${value}`;
		} else {
			ArrayPush(sorted, name, value);
		}
	}
	internal.sorted = sorted;
	return sorted;
}

/** @internal */
export function createHeadersInternal(): HeadersInternal {
	return { list: [], names: new Map(), sorted: undefined, immutable: false };
}

/**
 * A copy of a header list, which is not immutable.
 * @internal
 */
export function cloneHeadersInternal(internal: HeadersInternal): HeadersInternal {
	const clone = createHeadersInternal();
	const { list, names } = internal;
	for (let ii = 0; ii < list.length; ii += 2) {
		const key = list[ii]!;
		if (MapGet(clone.names, key) === undefined) {
			MapSet(clone.names, key, MapGet(names, key)!);
		}
		ArrayPush(clone.list, key, list[ii + 1]!);
	}
	return clone;
}

// https://fetch.spec.whatwg.org/#concept-header-list-get
/**
 * The values of the header whose name in lowercase is `key`, joined, or `null` with no such header.
 * @internal
 */
export function getHeader(internal: HeadersInternal, key: string): string | null {
	const { list } = internal;
	let combined: string | null = null;
	for (let ii = 0; ii < list.length; ii += 2) {
		if (list[ii] === key) {
			combined = combined === null ? list[ii + 1]! : `${combined}, ${list[ii + 1]!}`;
		}
	}
	return combined;
}

// https://fetch.spec.whatwg.org/#concept-headers-fill
/**
 * Appends each header of a list from `convertHeadersInit`.
 * @internal
 */
export function fillHeaders(internal: HeadersInternal, list: readonly string[]): void {
	for (let ii = 0; ii < list.length; ii += 2) {
		appendHeader(internal, list[ii]!, list[ii + 1]!);
	}
}

// https://fetch.spec.whatwg.org/#concept-headers-append
/** @internal */
export function appendHeader(internal: HeadersInternal, name: string, value: string): void {
	const key = parseHeaderName(name);
	const valueString = parseHeaderValue(value);
	if (internal.immutable) {
		throw new TypeError("Headers are immutable");
	}
	// https://fetch.spec.whatwg.org/#concept-header-list-append
	if (MapGet(internal.names, key) === undefined) {
		MapSet(internal.names, key, name);
	}
	ArrayPush(internal.list, key, valueString);
	internal.sorted = undefined;
}

export class Headers {
	readonly #internal: HeadersInternal;

	static {
		// https://webidl.spec.whatwg.org/#es-iterable
		// eslint-disable-next-line @typescript-eslint/unbound-method -- `@@iterator` is the same function object as `entries`
		defineInterface(this, { [SymbolIterator]: { value: this.prototype.entries, writable: true, configurable: true } });
		// eslint-disable-next-line @typescript-eslint/unbound-method
		headersEntries = this.prototype.entries;
		getHeadersInternal = headers => headers.#internal;
		isHeaders = (value: unknown): value is Headers => {
			try {
				// @ts-expect-error
				return #internal in value;
			} catch {
				return false;
			}
		};
	}

	// https://fetch.spec.whatwg.org/#dom-headers
	constructor(init?: Iterable<readonly [ string, string ]> | Record<string, string>);
	/** @internal */
	constructor(internal: InternalParameter<HeadersInternal>);
	constructor(init: unknown = undefined) {
		const internal = InternalParameter.unwrap<HeadersInternal>(init);
		if (internal === undefined) {
			this.#internal = createHeadersInternal();
			if (init !== undefined) {
				fillHeaders(this.#internal, convertHeadersInit(init));
			}
		} else {
			this.#internal = internal;
		}
	}

	// https://fetch.spec.whatwg.org/#dom-headers-append
	append(name: string, value: string): void;
	append(name: unknown, value: unknown): void {
		const internal = this.#internal;
		requireArguments(arguments.length, 2);
		appendHeader(internal, coerceByteString(name), coerceByteString(value));
	}

	// https://fetch.spec.whatwg.org/#dom-headers-delete
	delete(name: string): void;
	delete(name: unknown): void {
		const internal = this.#internal;
		requireArguments(arguments.length, 1);
		const key = parseHeaderName(coerceByteString(name));
		if (internal.immutable) {
			throw new TypeError("Headers are immutable");
		}
		const { list } = internal;
		let kept = 0;
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] !== key) {
				list[kept] = list[ii]!;
				list[kept + 1] = list[ii + 1]!;
				kept += 2;
			}
		}
		list.length = kept;
		MapDelete(internal.names, key);
		internal.sorted = undefined;
	}

	// https://fetch.spec.whatwg.org/#dom-headers-get
	get(name: string): string | null;
	get(name: unknown): string | null {
		const internal = this.#internal;
		requireArguments(arguments.length, 1);
		return getHeader(internal, parseHeaderName(coerceByteString(name)));
	}

	// https://fetch.spec.whatwg.org/#dom-headers-getsetcookie
	getSetCookie(): string[] {
		const { list } = this.#internal;
		const values: string[] = [];
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] === kSetCookie) {
				ArrayPush(values, list[ii + 1]!);
			}
		}
		return values;
	}

	// https://fetch.spec.whatwg.org/#dom-headers-has
	has(name: string): boolean;
	has(name: unknown): boolean {
		const { list } = this.#internal;
		requireArguments(arguments.length, 1);
		const key = parseHeaderName(coerceByteString(name));
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] === key) {
				return true;
			}
		}
		return false;
	}

	// https://fetch.spec.whatwg.org/#dom-headers-set
	set(name: string, value: string): void;
	set(name: unknown, value: unknown): void {
		const internal = this.#internal;
		requireArguments(arguments.length, 2);
		const nameString = coerceByteString(name);
		const key = parseHeaderName(nameString);
		const valueString = parseHeaderValue(coerceByteString(value));
		if (internal.immutable) {
			throw new TypeError("Headers are immutable");
		}
		// The first header with the name takes the value and keeps its casing, and the rest are
		// removed, compacting in place
		// https://fetch.spec.whatwg.org/#concept-header-list-set
		const { list } = internal;
		let kept = 0;
		let found = false;
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] !== key) {
				list[kept] = list[ii]!;
				list[kept + 1] = list[ii + 1]!;
				kept += 2;
			} else if (!found) {
				found = true;
				list[kept] = key;
				list[kept + 1] = valueString;
				kept += 2;
			}
		}
		list.length = kept;
		if (!found) {
			ArrayPush(list, key, valueString);
			MapSet(internal.names, key, nameString);
		}
		internal.sorted = undefined;
	}

	// https://webidl.spec.whatwg.org/#es-iterable-entries
	entries(): IterableIterator<[ string, string ]> {
		return new HeadersIterator(new InternalParameter({ internal: this.#internal, transform: toEntry, index: 0 }));
	}

	keys(): IterableIterator<string> {
		return new HeadersIterator(new InternalParameter({ internal: this.#internal, transform: toKey, index: 0 }));
	}

	values(): IterableIterator<string> {
		return new HeadersIterator(new InternalParameter({ internal: this.#internal, transform: toValue, index: 0 }));
	}

	// https://webidl.spec.whatwg.org/#es-forEach
	forEach(callback: (value: string, name: string, headers: Headers) => void, thisArg?: unknown): void;
	forEach(callback: unknown, thisArg: unknown = undefined): void {
		const internal = this.#internal;
		requireArguments(arguments.length, 1);
		if (typeof callback !== "function") {
			throw new TypeError("Provided value is not a function");
		}
		// The sorted list is read back each step, since the callback may change the headers
		for (let ii = 0; ii < sortAndCombine(internal).length; ii += 2) {
			type Callback = (this: unknown, value: string, name: string, headers: Headers) => void;
			const sorted = sortAndCombine(internal);
			FunctionCall(callback as Callback, thisArg, sorted[ii + 1]!, sorted[ii]!, this);
		}
	}
}

// https://webidl.spec.whatwg.org/#es-iterator-prototype-object
class HeadersIterator<Type> extends Iterator<Type, undefined> {
	readonly #internal: HeadersIteratorInternal<Type>;

	static {
		defineInterface(this, { [SymbolToStringTag]: { value: "Headers Iterator", configurable: true } });
		ReflectDeleteProperty(this.prototype, "constructor");
	}

	constructor(internal: unknown = undefined) {
		const unwrapped = InternalParameter.unwrap<HeadersIteratorInternal<Type>>(internal);
		if (unwrapped === undefined) {
			throw new TypeError("Illegal constructor");
		}
		super();
		this.#internal = unwrapped;
	}

	next(): IteratorResult<Type, undefined> {
		const state = this.#internal;
		// The sorted list is read back each step, since the headers may have changed
		const sorted = sortAndCombine(state.internal);
		if (state.index >= sorted.length) {
			return { value: undefined, done: true };
		}
		const name = sorted[state.index]!;
		const value = sorted[state.index + 1]!;
		state.index += 2;
		return { value: state.transform(name, value), done: false };
	}
}
