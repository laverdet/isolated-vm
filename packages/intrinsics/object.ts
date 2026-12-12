export const ObjectPrototype: object = Object.prototype;

export const ObjectAssign: typeof Object.assign = Object.assign;
export const ObjectCreate: typeof Object.create = Object.create;
export const ObjectDefineProperties: typeof Object.defineProperties = Object.defineProperties;
export const ObjectDefineProperty: typeof Object.defineProperty = Object.defineProperty;
export const ObjectEntries: typeof Object.entries = Object.entries;
export const ObjectFreeze: typeof Object.freeze = Object.freeze;
export const ObjectGetPrototypeOf: typeof Object.getPrototypeOf = Object.getPrototypeOf;
export const ObjectHasOwn: typeof Object.hasOwn = Object.hasOwn;
export const ObjectSetPrototypeOf: typeof Object.setPrototypeOf = Object.setPrototypeOf;

export const ObjectGetOwnPropertyDescriptor: typeof Object.getOwnPropertyDescriptor = function() {
	// Return a null-prototype descriptor, otherwise getters would be inherited
	const { getOwnPropertyDescriptor } = Object;
	return (object, key) => {
		const descriptor = getOwnPropertyDescriptor(object, key);
		return descriptor === undefined ? undefined : { __proto__: null, ...descriptor } as PropertyDescriptor;
	};
}();

export const kEmptyObject: Readonly<Record<PropertyKey, never>> = ObjectFreeze(ObjectCreate(null)) as never;
