// UTF-8 conversions for the rest of the runtime, which has no use for a `TextEncoder` or `TextDecoder`
import type { AllowSharedBufferSource } from "isolated-vm:runtime";
import { WeakRef, WeakRefDeref } from "@isolated-vm/intrinsics";
import { StringReader, StringWriter } from "isolated-vm:runtime";

/** Returns a function which returns the result of `make`, held weakly between calls */
function makeWeakSingleton<Type extends WeakKey>(make: () => Type): () => Type {
	let ref: WeakRef<Type> | undefined;
	return () => {
		let value = ref && WeakRefDeref(ref);
		if (value === undefined) {
			value = make();
			ref = new WeakRef(value);
		}
		return value;
	};
}

// Held weakly for snapshots, because they are host objects. Every use flushes, so they hold no state.
const writer = makeWeakSingleton(() => new StringWriter());
const reader = makeWeakSingleton(() => new StringReader("utf-8", false, false));
const readerWithoutBOM = makeWeakSingleton(() => new StringReader("utf-8", false, true));

// https://encoding.spec.whatwg.org/#utf-8-encode
/** @internal */
export function utf8Encode(input: string): Uint8Array<ArrayBuffer> {
	return writer().write(input, true).destination as Uint8Array<ArrayBuffer>;
}

// https://encoding.spec.whatwg.org/#utf-8-decode
/** A leading byte order mark is dropped. */
/** @internal */
export function utf8Decode(input: AllowSharedBufferSource): string {
	return reader().read(input, true) ?? "";
}

// https://encoding.spec.whatwg.org/#utf-8-decode-without-bom
/** A leading byte order mark decodes as U+FEFF. */
/** @internal */
export function utf8DecodeWithoutBOM(input: AllowSharedBufferSource): string {
	return readerWithoutBOM().read(input, true) ?? "";
}
