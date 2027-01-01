// https://w3c.github.io/FileAPI/#file-section
import type { BlobInternal, BlobPart, BlobPropertyBag } from "./blob.js";
import { DateNow, StringToWellFormed, kEmptyObject } from "@isolated-vm/intrinsics";
import { InternalParameter, coerceLongLong, defineInterface, requireArguments } from "@isolated-vm/runtime/webidl";
import { Blob, convertBlobParts, convertBlobPropertyBag, createBlobInternal } from "./blob.js";

// https://w3c.github.io/FileAPI/#dictdef-filepropertybag
export interface FilePropertyBag extends BlobPropertyBag {
	lastModified?: number;
}

/**
 * State of a `File`, besides what it has as a `Blob`.
 * @internal
 */
export interface FileInternal {
	readonly blob: BlobInternal;
	readonly name: string;
	readonly lastModified: number;
}

// Private state accessors, assigned from within the class body
/** @internal */ export let getFileInternal: (file: File) => FileInternal;
/** @internal */ export let isFile: (value: unknown) => value is File;

export class File extends Blob {
	readonly #internal: FileInternal;

	static {
		defineInterface(this);
		getFileInternal = file => file.#internal;
		isFile = (value: unknown): value is File => {
			try {
				// @ts-expect-error
				return #internal in value;
			} catch {
				return false;
			}
		};
	}

	// https://w3c.github.io/FileAPI/#dom-file-file
	constructor(fileBits: Iterable<BlobPart>, fileName: string, options?: FilePropertyBag);
	/** @internal */
	constructor(internal: InternalParameter<FileInternal>);
	constructor(fileBits: unknown, fileName?: unknown, options: unknown = undefined) {
		let internal = InternalParameter.unwrap<FileInternal>(fileBits);
		if (internal === undefined) {
			requireArguments(arguments.length, 2);
			const parts = convertBlobParts(fileBits);
			// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
			const name = StringToWellFormed(`${fileName}`);
			// The members of the inherited dictionary are read first
			const bag = convertBlobPropertyBag(options);
			const { lastModified } = (options ?? kEmptyObject) as FilePropertyBag;
			const modified = lastModified === undefined ? undefined : coerceLongLong(lastModified);
			internal = { blob: createBlobInternal(parts, bag), name, lastModified: modified ?? DateNow() };
		}
		super(new InternalParameter(internal.blob));
		this.#internal = internal;
	}

	get name(): string { return this.#internal.name; }
	get lastModified(): number { return this.#internal.lastModified; }
}
