import { Error, ErrorPrototype, ObjectSetPrototypeOf, ReflectConstruct, ReflectDeleteProperty } from "@isolated-vm/intrinsics";
import { defineConstants, defineInterface } from "@isolated-vm/runtime/webidl";
import { realm } from "isolated-vm:runtime";

// https://webidl.spec.whatwg.org/#idl-DOMException-error-names
const legacyCodes: Record<string, number | undefined> = {
	// @ts-expect-error
	__proto__: null,
	IndexSizeError: 1,
	HierarchyRequestError: 3,
	WrongDocumentError: 4,
	InvalidCharacterError: 5,
	NoModificationAllowedError: 7,
	NotFoundError: 8,
	NotSupportedError: 9,
	InUseAttributeError: 10,
	InvalidStateError: 11,
	SyntaxError: 12,
	InvalidModificationError: 13,
	NamespaceError: 14,
	InvalidAccessError: 15,
	TypeMismatchError: 17,
	SecurityError: 18,
	NetworkError: 19,
	AbortError: 20,
	URLMismatchError: 21,
	QuotaExceededError: 22,
	TimeoutError: 23,
	InvalidNodeTypeError: 24,
	DataCloneError: 25,
};

interface DOMExceptionInternal {
	readonly message: string;
	readonly name: string;
	readonly code: number;
}

/**
 * Makes each `DOMException` and holds its state. It is constructed with the `new.target` of
 * `DOMException`, which can't extend `Error` itself since the interface object doesn't inherit from
 * it.
 */
class DOMExceptionBrand extends Error {
	readonly #internal: DOMExceptionInternal;

	constructor(message: string, internal: DOMExceptionInternal) {
		super(message);
		this.#internal = internal;
	}

	/** Throws a `TypeError` for anything which isn't a `DOMException`. */
	static internal(this: void, error: DOMException): DOMExceptionInternal {
		return (error as unknown as DOMExceptionBrand).#internal;
	}
}

const getDOMExceptionInternal = DOMExceptionBrand.internal;

/* eslint-disable @typescript-eslint/no-unsafe-declaration-merging, @typescript-eslint/no-empty-object-type -- the constructor returns an object made by `Error` */
export interface DOMException extends Error {}

// https://webidl.spec.whatwg.org/#idl-DOMException
export class DOMException {
	/* eslint-enable @typescript-eslint/no-unsafe-declaration-merging, @typescript-eslint/no-empty-object-type */
	declare static readonly INDEX_SIZE_ERR: 1;
	declare static readonly DOMSTRING_SIZE_ERR: 2;
	declare static readonly HIERARCHY_REQUEST_ERR: 3;
	declare static readonly WRONG_DOCUMENT_ERR: 4;
	declare static readonly INVALID_CHARACTER_ERR: 5;
	declare static readonly NO_DATA_ALLOWED_ERR: 6;
	declare static readonly NO_MODIFICATION_ALLOWED_ERR: 7;
	declare static readonly NOT_FOUND_ERR: 8;
	declare static readonly NOT_SUPPORTED_ERR: 9;
	declare static readonly INUSE_ATTRIBUTE_ERR: 10;
	declare static readonly INVALID_STATE_ERR: 11;
	declare static readonly SYNTAX_ERR: 12;
	declare static readonly INVALID_MODIFICATION_ERR: 13;
	declare static readonly NAMESPACE_ERR: 14;
	declare static readonly INVALID_ACCESS_ERR: 15;
	declare static readonly VALIDATION_ERR: 16;
	declare static readonly TYPE_MISMATCH_ERR: 17;
	declare static readonly SECURITY_ERR: 18;
	declare static readonly NETWORK_ERR: 19;
	declare static readonly ABORT_ERR: 20;
	declare static readonly URL_MISMATCH_ERR: 21;
	declare static readonly QUOTA_EXCEEDED_ERR: 22;
	declare static readonly TIMEOUT_ERR: 23;
	declare static readonly INVALID_NODE_TYPE_ERR: 24;
	declare static readonly DATA_CLONE_ERR: 25;

	static {
		defineInterface(this);
		defineConstants(this, {
			INDEX_SIZE_ERR: 1,
			DOMSTRING_SIZE_ERR: 2,
			HIERARCHY_REQUEST_ERR: 3,
			WRONG_DOCUMENT_ERR: 4,
			INVALID_CHARACTER_ERR: 5,
			NO_DATA_ALLOWED_ERR: 6,
			NO_MODIFICATION_ALLOWED_ERR: 7,
			NOT_FOUND_ERR: 8,
			NOT_SUPPORTED_ERR: 9,
			INUSE_ATTRIBUTE_ERR: 10,
			INVALID_STATE_ERR: 11,
			SYNTAX_ERR: 12,
			INVALID_MODIFICATION_ERR: 13,
			NAMESPACE_ERR: 14,
			INVALID_ACCESS_ERR: 15,
			VALIDATION_ERR: 16,
			TYPE_MISMATCH_ERR: 17,
			SECURITY_ERR: 18,
			NETWORK_ERR: 19,
			ABORT_ERR: 20,
			URL_MISMATCH_ERR: 21,
			QUOTA_EXCEEDED_ERR: 22,
			TIMEOUT_ERR: 23,
			INVALID_NODE_TYPE_ERR: 24,
			DATA_CLONE_ERR: 25,
		});
		// The interface object doesn't inherit from `Error`, but the prototype does
		ObjectSetPrototypeOf(this.prototype, ErrorPrototype);
	}

	constructor(message?: string, name?: string);
	constructor(message: unknown = "", name: unknown = "Error") {
		// `DOMString` conversions, which throw for a symbol
		// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
		const messageString = `${message}`;
		// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
		const nameString = `${name}`;
		const internal: DOMExceptionInternal = { message: messageString, name: nameString, code: legacyCodes[nameString] ?? 0 };
		// `Error` omits the frames up to and including `new.target` from the stack trace. v8 takes the
		// header of the trace from the message given here, and not from the `message` getter.
		const error = ReflectConstruct(DOMExceptionBrand, [ messageString, internal ], new.target) as unknown as DOMException;
		ReflectDeleteProperty(error, "message");
		// eslint-disable-next-line no-constructor-return
		return error;
	}

	get message(): string { return getDOMExceptionInternal(this).message; }
	get name(): string { return getDOMExceptionInternal(this).name; }
	get code(): number { return getDOMExceptionInternal(this).code; }
}

// https://html.spec.whatwg.org/multipage/webappapis.html#report-an-exception
export function reportException(error: unknown): void {
	try {
		realm.uncaughtExceptionHandler?.(error);
	} catch {}
}
