/* eslint-disable @typescript-eslint/no-base-to-string */
/* eslint-disable @typescript-eslint/restrict-template-expressions */
// https://xhr.spec.whatwg.org/#interface-formdata
import type { Blob } from "@isolated-vm/runtime/fileapi";
import { ArrayPush, DateNow, FunctionCall, ReflectDeleteProperty, StringToWellFormed, SymbolIterator, SymbolToStringTag, TypeError } from "@isolated-vm/intrinsics";
import { getBlobInternal, isBlob } from "@isolated-vm/runtime/fileapi/blob";
import { File, getFileInternal, isFile } from "@isolated-vm/runtime/fileapi/file";
import { InternalParameter, defineInterface, requireArguments } from "@isolated-vm/runtime/webidl";

// https://xhr.spec.whatwg.org/#formdataentryvalue
export type FormDataEntryValue = File | string;

/**
 * The entry list of a `FormData`, which is flat: `name, value, name, value, ...`
 * @internal
 */
export type FormDataEntryList = FormDataEntryValue[];

// What an iterator yields for each entry
type IteratorTransform<Type> = (name: string, value: FormDataEntryValue) => Type;
const toEntry: IteratorTransform<[ string, FormDataEntryValue ]> = (name, value) => [ name, value ];
const toKey: IteratorTransform<string> = name => name;
const toValue: IteratorTransform<FormDataEntryValue> = (name, value) => value;

interface FormDataIteratorInternal<Type> {
	list: FormDataEntryList;
	transform: IteratorTransform<Type>;
	index: number;
}

// Private state accessors, assigned from within the class body
/** @internal */ export let getFormDataEntryList: (formData: FormData) => FormDataEntryList;
/** @internal */ export let isFormData: (value: unknown) => value is FormData;

// https://xhr.spec.whatwg.org/#create-an-entry
/**
 * Converts the value of `append` and `set`, which have an overload for strings and one for blobs. A
 * blob becomes a `File`, and a file which is given another name becomes another `File`.
 */
function convertEntryValue(count: number, value: unknown, filename: unknown): FormDataEntryValue {
	if (isBlob(value)) {
		const name = filename === undefined ? undefined : StringToWellFormed(`${filename}`);
		if (isFile(value)) {
			if (name === undefined) {
				return value;
			}
			const internal = getFileInternal(value);
			return new File(new InternalParameter({ blob: internal.blob, name, lastModified: internal.lastModified }));
		}
		return new File(new InternalParameter({ blob: getBlobInternal(value), name: name ?? "blob", lastModified: DateNow() }));
	} else if (count > 2) {
		throw new TypeError("Provided value is not of type 'Blob'");
	}
	return StringToWellFormed(`${value}`);
}

export class FormData {
	readonly #list: FormDataEntryList;

	static {
		// https://webidl.spec.whatwg.org/#es-iterable
		// eslint-disable-next-line @typescript-eslint/unbound-method -- `@@iterator` is the same function object as `entries`
		defineInterface(this, { [SymbolIterator]: { value: this.prototype.entries, writable: true, configurable: true } });
		getFormDataEntryList = formData => formData.#list;
		isFormData = (value: unknown): value is FormData => {
			try {
				// @ts-expect-error
				return #list in value;
			} catch {
				return false;
			}
		};
	}

	// https://xhr.spec.whatwg.org/#dom-formdata
	/** There are no form elements, so nothing but `undefined` is a form. */
	constructor(form?: undefined, submitter?: null);
	/** @internal */
	constructor(list: InternalParameter<FormDataEntryList>);
	constructor(form: unknown = undefined, submitter: unknown = undefined) {
		const list = InternalParameter.unwrap<FormDataEntryList>(form);
		if (list === undefined) {
			if (form !== undefined) {
				throw new TypeError("Provided value is not of type 'HTMLFormElement'");
			} else if (submitter != null) {
				throw new TypeError("Provided value is not of type 'HTMLElement'");
			}
		}
		this.#list = list ?? [];
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-append
	append(name: string, value: string): void;
	append(name: string, blobValue: Blob, filename?: string): void;
	append(name: unknown, value: unknown, filename: unknown = undefined): void {
		const list = this.#list;
		requireArguments(arguments.length, 2);
		const nameString = StringToWellFormed(`${name}`);
		ArrayPush(list, nameString, convertEntryValue(arguments.length, value, filename));
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-delete
	delete(name: string): void;
	delete(name: unknown): void {
		const list = this.#list;
		requireArguments(arguments.length, 1);
		const nameString = StringToWellFormed(`${name}`);
		let kept = 0;
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] !== nameString) {
				list[kept] = list[ii]!;
				list[kept + 1] = list[ii + 1]!;
				kept += 2;
			}
		}
		list.length = kept;
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-get
	get(name: string): FormDataEntryValue | null;
	get(name: unknown): FormDataEntryValue | null {
		const list = this.#list;
		requireArguments(arguments.length, 1);
		const nameString = StringToWellFormed(`${name}`);
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] === nameString) {
				return list[ii + 1]!;
			}
		}
		return null;
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-getall
	getAll(name: string): FormDataEntryValue[];
	getAll(name: unknown): FormDataEntryValue[] {
		const list = this.#list;
		requireArguments(arguments.length, 1);
		const nameString = StringToWellFormed(`${name}`);
		const values: FormDataEntryValue[] = [];
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] === nameString) {
				ArrayPush(values, list[ii + 1]!);
			}
		}
		return values;
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-has
	has(name: string): boolean;
	has(name: unknown): boolean {
		const list = this.#list;
		requireArguments(arguments.length, 1);
		const nameString = StringToWellFormed(`${name}`);
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] === nameString) {
				return true;
			}
		}
		return false;
	}

	// https://xhr.spec.whatwg.org/#dom-formdata-set
	set(name: string, value: string): void;
	set(name: string, blobValue: Blob, filename?: string): void;
	set(name: unknown, value: unknown, filename: unknown = undefined): void {
		const list = this.#list;
		requireArguments(arguments.length, 2);
		const nameString = StringToWellFormed(`${name}`);
		const entryValue = convertEntryValue(arguments.length, value, filename);
		// The first entry with the name takes the value, and the rest are removed, compacting in place
		let kept = 0;
		let found = false;
		for (let ii = 0; ii < list.length; ii += 2) {
			if (list[ii] !== nameString) {
				list[kept] = list[ii]!;
				list[kept + 1] = list[ii + 1]!;
				kept += 2;
			} else if (!found) {
				found = true;
				list[kept] = nameString;
				list[kept + 1] = entryValue;
				kept += 2;
			}
		}
		list.length = kept;
		if (!found) {
			ArrayPush(list, nameString, entryValue);
		}
	}

	// https://webidl.spec.whatwg.org/#es-iterable-entries
	entries(): IterableIterator<[ string, FormDataEntryValue ]> {
		return new FormDataIterator(new InternalParameter({ list: this.#list, transform: toEntry, index: 0 }));
	}

	keys(): IterableIterator<string> {
		return new FormDataIterator(new InternalParameter({ list: this.#list, transform: toKey, index: 0 }));
	}

	values(): IterableIterator<FormDataEntryValue> {
		return new FormDataIterator(new InternalParameter({ list: this.#list, transform: toValue, index: 0 }));
	}

	// https://webidl.spec.whatwg.org/#es-forEach
	forEach(callback: (value: FormDataEntryValue, name: string, formData: FormData) => void, thisArg?: unknown): void;
	forEach(callback: unknown, thisArg: unknown = undefined): void {
		const list = this.#list;
		requireArguments(arguments.length, 1);
		if (typeof callback !== "function") {
			throw new TypeError("Provided value is not a function");
		}
		// The length is read back each step, since the callback may change the list
		for (let ii = 0; ii < list.length; ii += 2) {
			type Callback = (this: unknown, value: FormDataEntryValue, name: string, formData: FormData) => void;
			FunctionCall(callback as Callback, thisArg, list[ii + 1]!, list[ii] as string, this);
		}
	}
}

// https://webidl.spec.whatwg.org/#es-iterator-prototype-object
class FormDataIterator<Type> extends Iterator<Type, undefined> {
	readonly #internal: FormDataIteratorInternal<Type>;

	static {
		defineInterface(this, { [SymbolToStringTag]: { value: "FormData Iterator", configurable: true } });
		ReflectDeleteProperty(this.prototype, "constructor");
	}

	constructor(internal: unknown = undefined) {
		const unwrapped = InternalParameter.unwrap<FormDataIteratorInternal<Type>>(internal);
		if (unwrapped === undefined) {
			throw new TypeError("Illegal constructor");
		}
		super();
		this.#internal = unwrapped;
	}

	next(): IteratorResult<Type, undefined> {
		const state = this.#internal;
		// The list may have changed since the last step
		const { list } = state;
		if (state.index >= list.length) {
			return { value: undefined, done: true };
		}
		const name = list[state.index] as string;
		const value = list[state.index + 1]!;
		state.index += 2;
		return { value: state.transform(name, value), done: false };
	}
}
