const button = document.querySelector("#flash");
const status = document.querySelector("#status");
const builds = {
  "ESP32-S3": {
    board: "Seeed reTerminal Sticky", file: "Darkwatch-Postcards-Sticky-v0.3.0.bin",
    sha256: "579fbb4aa57cf4c4b9d3729755866c4b007ece9db429ae0195f68205d4fd4fa0",
    md5: "5f988ec63efd454f9d73bb890fd29480"
  },
  "ESP32-P4": {
    board: "M5Stack Tab5", file: "Darkwatch-Tab5-Orbital-v0.3.1-before-v3.bin",
    sha256: "fe3ef4d4df3966a42d4485403479f8e964d3a1a00f1d64a8abe2cd5602da4143",
    md5: "e56cfaf526577ae929a0d89480a6c91b"
  }
};

async function install() {
  button.disabled = true;
  let transport;
  try {
    const port = await navigator.serial.requestPort();
    status.textContent = "Connecting to the receiver…";
    const { Transport, ESPLoader } = await import("https://cdn.jsdelivr.net/npm/esptool-js@0.7.1/bundle.js");
    transport = new Transport(port);
    const loader = new ESPLoader({ transport, baudrate: 115200 });
    await loader.main();
    const chip = loader.chip.CHIP_NAME;
    const build = builds[chip];
    if (!build) throw new Error("This chip has no supported Darkwatch receiver build.");
    if (chip === "ESP32-P4") {
      const revision = await loader.chip.getChipRevision(loader);
      if (!Number.isInteger(revision) || revision < 0 || revision >= 300)
        throw new Error("The Tab5 build requires a confirmed ESP32-P4 revision earlier than v3.");
    }
    if (!window.confirm("Detected " + chip + ". Confirm the connected board is your " + build.board +
      ". Install Darkwatch Postcards and replace its current firmware?")) {
      status.textContent = "Installation canceled before writing.";
      return;
    }
    status.textContent = "Fetching firmware for " + build.board + "…";
    const response = await fetch("./firmware/" + build.file);
    if (!response.ok) throw new Error("Could not fetch the firmware. Please retry.");
    const data = new Uint8Array(await response.arrayBuffer());
    const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", data));
    if (Array.from(digest, byte => byte.toString(16).padStart(2, "0")).join("") !== build.sha256)
      throw new Error("Firmware checksum failed. Reload the page and retry.");
    await loader.writeFlash({
      fileArray: [{ address: 0, data }], flashSize: "keep", flashMode: "keep", flashFreq: "keep",
      compress: true, eraseAll: false, calculateMD5Hash: () => build.md5,
      reportProgress: (_, written, total) => {
        status.textContent = written === total ? "Verifying the write…" :
          "Flashing " + build.board + " · " + Math.floor(written * 100 / total) + "%";
      }
    });
    try {
      await loader.after();
      status.textContent = "Firmware verified. Your " + build.board + " is ready to restart.";
    } catch {
      status.textContent = "Firmware verified. Press Reset on your receiver to start it.";
    }
  } catch (error) {
    status.textContent = error.name === "NotFoundError" ? "No port selected." :
      "Installation stopped. " + error.message;
  } finally {
    if (transport) {
      try { await transport.disconnect(); } catch { /* Port may already be unplugged. */ }
    }
    button.disabled = false;
  }
}

if (window.isSecureContext && navigator.serial) {
  status.textContent = "";
  button.disabled = false;
  button.addEventListener("click", install);
} else {
  status.textContent = "Open this HTTPS page in desktop Chrome or Edge to flash over USB.";
}
