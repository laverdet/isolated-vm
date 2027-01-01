import "@isolated-vm/intrinsics/install";
import { Blob, File } from "@isolated-vm/runtime/fileapi";
import { exposeInterface } from "@isolated-vm/runtime/webidl";

exposeInterface(Blob);
exposeInterface(File);
