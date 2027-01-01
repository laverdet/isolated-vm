/* eslint-disable @typescript-eslint/unbound-method */
import type { GetterOf, UnboundOf } from "./utility.js";
import { makeFreeFunction, makeFreeGetter } from "./utility.js";

export const RegExpPrototype: RegExp = RegExp.prototype;

export const RegExpExec: UnboundOf<RegExp, "exec"> = makeFreeFunction(RegExpPrototype.exec);
export const RegExpFlags: GetterOf<RegExp, "flags"> = makeFreeGetter(RegExpPrototype, "flags");
export const RegExpSource: GetterOf<RegExp, "source"> = makeFreeGetter(RegExpPrototype, "source");
