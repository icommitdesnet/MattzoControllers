(() => {
  const navigation = document.getElementById("mc-navigation");
  if (navigation) {
    const activePath = window.location.pathname;
    navigation.innerHTML = `
      <div class="site-header">
        <div class="site-header__inner">
          <a class="brand" href="https://mattzobricks.com/">
            <img class="brand__mark" src="/web/mattze_head.jpg" alt="MB">
            <span>
              <span class="brand__name">Mattzo<span>Bricks</span></span>
              <span class="brand__tagline">Intelligent LEGO trains</span>
            </span>
          </a>
          <span class="product-label">Mattzo<br>Layout Controller</span>
        </div>
      </div>
      <nav class="site-nav" aria-label="Configuration pages">
        <div class="site-nav__inner">
          <a href="/" ${activePath === "/" ? 'aria-current="page"' : ""}>Network settings</a>
          <a href="/controller" ${activePath === "/controller" ? 'aria-current="page"' : ""}>Controller settings</a>
          <a href="/import-export" ${activePath === "/import-export" ? 'aria-current="page"' : ""}>Import / export</a>
          <a href="/about" ${activePath === "/about" ? 'aria-current="page"' : ""}>About</a>
        </div>
      </nav>`;
  }

  window.MattzoWebFramework = Object.freeze({
    setStatus(element, message, error = false) {
      element.textContent = message;
      element.className = error ? "status error" : "status";
      element.setAttribute("role", "status");
      element.setAttribute("aria-live", "polite");
    }
  });

  function configureUpload(fileId, buttonId, statusId, endpoint, parseHtmlResponse) {
    const fileInput = document.getElementById(fileId);
    const uploadButton = document.getElementById(buttonId);
    const status = document.getElementById(statusId);
    if (!fileInput || !uploadButton || !status) return;

    uploadButton.addEventListener("click", async () => {
      const file = fileInput.files[0];
      if (!file) {
        window.MattzoWebFramework.setStatus(status, "Select a JSON file to upload.", true);
        return;
      }
      if (!file.name.toLowerCase().endsWith(".json")) {
        window.MattzoWebFramework.setStatus(status, "Choose a .json configuration file.", true);
        return;
      }

      uploadButton.disabled = true;
      window.MattzoWebFramework.setStatus(status, "Validating and uploading...");
      try {
        const content = await file.text();
        JSON.parse(content);
        const response = await fetch(endpoint, {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: content
        });
        const responseBody = await response.text();
        const message = parseHtmlResponse
          ? new DOMParser().parseFromString(responseBody, "text/html").body.textContent.trim()
          : responseBody.trim();
        window.MattzoWebFramework.setStatus(
          status,
          response.ok ? message : `Upload failed: ${message}`,
          !response.ok
        );
        if (response.ok) fileInput.value = "";
      } catch (error) {
        window.MattzoWebFramework.setStatus(status, `Upload failed: ${error.message}`, true);
      } finally {
        uploadButton.disabled = false;
      }
    });
  }

  configureUpload(
    "network-config-file",
    "upload-network-config",
    "network-config-transfer-status",
    "/upload-network-config",
    false
  );
  configureUpload(
    "controller-config-file",
    "upload-controller-config",
    "controller-config-transfer-status",
    "/save-controller-config",
    true
  );
})();
