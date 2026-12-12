(() => {
  const container = document.getElementById("about-information");

  function addSection(title, entries) {
    const section = document.createElement("section");
    section.className = "card about-section";

    const heading = document.createElement("h2");
    heading.textContent = title;
    section.append(heading);

    const list = document.createElement("dl");
    list.className = "about-values";
    entries.forEach(([label, value]) => {
      const term = document.createElement("dt");
      term.textContent = label;
      const description = document.createElement("dd");
      description.textContent = String(value);
      list.append(term, description);
    });
    section.append(list);
    container.append(section);
  }

  async function fetchJson(url) {
    const response = await fetch(url);
    if (response.redirected) {
      throw new Error(`The firmware redirected the hardware-information request to ${new URL(response.url).pathname}. Update the controller firmware.`);
    }
    if (!response.ok) {
      throw new Error(`Could not load hardware information (HTTP ${response.status}).`);
    }

    const body = await response.text();
    try {
      return JSON.parse(body);
    } catch {
      const contentType = response.headers.get("content-type") || "missing Content-Type";
      const responsePath = new URL(response.url).pathname;
      throw new Error(`Hardware information was not JSON (HTTP ${response.status}, ${contentType}, ${responsePath}). Update the controller firmware.`);
    }
  }

  fetchJson("/about/data")
    .then(data => {
      const hardware = data.hardware;
      const yesNo = value => value ? "Yes" : "No";

      container.replaceChildren();
      addSection("Firmware", [
        ["Build", data.firmwareBuild]
      ]);
      addSection("Controller", [
        ["MattzoController ID", data.controllerId]
      ]);
      addSection("Compiled board and expansion directives", [
        ["USE_PCA9685", yesNo(hardware.pca9685.enabled)],
        ["NUM_PCA9685s", hardware.pca9685.boards],
        ["PCA9685_OE_PIN_INSTALLED", yesNo(hardware.pca9685.oePinInstalled)],
        ["PCA9685_OE_PIN (GPIO)", hardware.pca9685.oePin],
        ["USE_MCP23017", yesNo(hardware.mcp23017.enabled)],
        ["NUM_MCP23017s", hardware.mcp23017.boards],
        ["USE_U8G2", yesNo(hardware.u8g2Display)],
        ["STATUS_LED_PIN_INSTALLED", yesNo(hardware.statusLed.installed)],
        ["STATUS_LED_PIN (GPIO)", hardware.statusLed.pin],
        ["STATUS_LED_REVERSE", yesNo(hardware.statusLed.reversed)],
        ["STATUS_LED_POWER", hardware.statusLed.power]
      ]);
    })
    .catch(error => {
      container.textContent = error.message;
      container.className = "status error";
    });
})();
