import { describe, expect, it } from "vitest";

import { isMap } from "./addMods";

describe("isMap", () => {
  it("knows a shared map by its name, also with .zip after it", () => {
    expect(isMap("/x/deadrac-museum-ntsc.deadrac-map")).toBe(true);
    expect(isMap("/Download/deadrac-museum-ntsc.deadrac-map.zip")).toBe(true);
    expect(isMap("C:\\maps\\Museum.OPENRAC-MAP")).toBe(true);
    expect(isMap("/x/lock-strafe.zip")).toBe(false);
    expect(isMap("/x/deadrac-map.zip")).toBe(false);
  });
});
