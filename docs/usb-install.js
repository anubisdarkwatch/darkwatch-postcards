const button = document.querySelector("#flash");
const status = document.querySelector("#status");
const builds = {
  "ESP32-S3": {
    board: "Seeed reTerminal Sticky", file: "Darkwatch-Postcards-Sticky-v0.2.0.bin",
    sha256: "705dcc79a931cca0ca08876cca376dfddc29cb3ae2928920c4bc85cf4f819de5",
    md5: "4a34e3d81800db5dab4920c1be385801"
  },
  "ESP32-P4": {
    board: "M5Stack Tab5", file: "Darkwatch-Tab5-Color-UI-before-v3.bin",
    sha256: "6f69f670510e7762198e9cf5f7e55ccf8e200c75f6ca5cd84aac0d4922ac3653",
    md5: "e7c723a62e038639dcdad369cd9d8cd9"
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
