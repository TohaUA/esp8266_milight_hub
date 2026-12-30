(function () {
  // The bundles are always loaded from the hub itself, so the UI matches the firmware it
  // shipped with. Filenames carry a content hash and are cached by the browser.
  const files = [
    { type: "stylesheet", path: "{{bundle_css:local_filename}}" },
    { type: "script", path: "{{bundle_js:local_filename}}" },
  ];

  function createStylesheetLink(href) {
    const link = document.createElement("link");
    link.rel = "stylesheet";
    link.href = href;
    return link;
  }

  function createScript(src) {
    const script = document.createElement("script");
    script.src = src;
    script.defer = true;
    return script;
  }

  // The ESP8266 sometimes fails to serve a large file under load, hence the retries
  function tryLoadUrl(url, retryCount = 0, maxRetries = 5) {
    return fetch(url)
      .then((response) => {
        if (!response.ok) {
          throw new Error("Network response was not ok");
        }
        return Promise.resolve(response);
      })
      .catch((error) => {
        if (retryCount < maxRetries) {
          console.warn(`Retrying ${url} (${retryCount + 1}/${maxRetries})`);
          return tryLoadUrl(url, retryCount + 1, maxRetries);
        } else {
          throw error;
        }
      });
  }

  function loadPage() {
    let currentFileIndex = 0;

    function loadNextFile() {
      if (currentFileIndex >= files.length) {
        document.getElementById("loading").style.display = "none";
        return;
      }

      const file = files[currentFileIndex];

      tryLoadUrl(file.path)
        .then((response) => {
          if (!response.ok) {
            throw new Error("Failed to load file");
          }
          return response.blob();
        })
        .then((blob) => {
          const url = URL.createObjectURL(blob);
          let element;

          if (file.type === "stylesheet") {
            element = createStylesheetLink(url);
          } else if (file.type === "script") {
            element = createScript(url);
          }

          document.head.appendChild(element);
          currentFileIndex++;
          loadNextFile();
        })
        .catch((error) => {
          console.error(`Failed to load file: ${file.path}`, error);
          currentFileIndex++;
          loadNextFile();
        });
    }

    // Start loading files
    loadNextFile();
  }

  document.addEventListener("DOMContentLoaded", () => {
    loadPage();
  });
})();
