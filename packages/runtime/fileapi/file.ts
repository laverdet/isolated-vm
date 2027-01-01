// https://w3c.github.io/FileAPI/#file-section
import type { BlobPart, BlobPropertyBag } from "./blob.js";
import { DateNow, StringToWellFormed, kEmptyObject } from "@isolated-vm/intrinsics";
import { InternalParameter, coerceLongLong, defineInterface, requireArguments } from "@isolated-vm/runtime/webidl";
import { Blob, convertBlobParts, convertBlobPropertyBag, createBlobInternal } from "./blob.js";

// https://w3c.github.io/FileAPI/#dictdef-filepropertybag
export interface FilePropertyBag extends BlobPropertyBag {
	lastModified?: number;
}

export class File extends Blob {
	readonly #name: string;
	readonly #lastModified: number;

	static { defineInterface(this); }

	// https://w3c.github.io/FileAPI/#dom-file-file
	constructor(fileBits: Iterable<BlobPart>, fileName: string, options?: FilePropertyBag);
	constructor(fileBits: unknown, fileName: unknown, options: unknown = undefined) {
		requireArguments(arguments.length, 2);
		const parts = convertBlobParts(fileBits);
		// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
		const name = StringToWellFormed(`${fileName}`);
		// The members of the inherited dictionary are read first
		const bag = convertBlobPropertyBag(options);
		const { lastModified } = (options ?? kEmptyObject) as FilePropertyBag;
		const modified = lastModified === undefined ? undefined : coerceLongLong(lastModified);
		super(new InternalParameter(createBlobInternal(parts, bag)));
		this.#name = name;
		this.#lastModified = modified ?? DateNow();
	}

	get name(): string { return this.#name; }
	get lastModified(): number { return this.#lastModified; }
}
