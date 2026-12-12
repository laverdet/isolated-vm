export const ObjectPrototype: object = Object.prototype;

export const ObjectCreate: typeof Object.create = Object.create;
export const ObjectDefineProperties: typeof Object.defineProperties = Object.defineProperties;
export const ObjectDefineProperty: typeof Object.defineProperty = Object.defineProperty;
export const ObjectEntries: typeof Object.entries = Object.entries;
export const ObjectFreeze: typeof Object.freeze = Object.freeze;
export const ObjectGetOwnPropertyDescriptor: typeof Object.getOwnPropertyDescriptor = Object.getOwnPropertyDescriptor;
export const ObjectGetPrototypeOf: typeof Object.getPrototypeOf = Object.getPrototypeOf;
export const ObjectSetPrototypeOf: typeof Object.setPrototypeOf = Object.setPrototypeOf;

export const kEmptyObject: Readonly<Record<PropertyKey, never>> = ObjectFreeze(ObjectCreate(null)) as never;
