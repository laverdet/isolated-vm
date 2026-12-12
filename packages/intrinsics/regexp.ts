import type { GetterOf } from "./utility.js";
import { makeFreeGetter } from "./utility.js";

export const RegExpPrototype: RegExp = RegExp.prototype;

export const RegExpFlags: GetterOf<RegExp, "flags"> = makeFreeGetter(RegExpPrototype, "flags");
export const RegExpSource: GetterOf<RegExp, "source"> = makeFreeGetter(RegExpPrototype, "source");
