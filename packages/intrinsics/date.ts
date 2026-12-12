/* eslint-disable @typescript-eslint/unbound-method */
import type { UnboundOf } from "./utility.js";
import { makeFreeFunction } from "./utility.js";

const DatePrototype: Date = Date.prototype;

export const DateNow: typeof Date.now = Date.now;
export const DateGetTime: UnboundOf<Date, "getTime"> = makeFreeFunction(DatePrototype.getTime);
export const DateToISOString: UnboundOf<Date, "toISOString"> = makeFreeFunction(DatePrototype.toISOString);
