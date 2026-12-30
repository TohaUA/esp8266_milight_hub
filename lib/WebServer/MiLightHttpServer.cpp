#include <FS.h>
#include <WiFiUdp.h>
#include <IntParsing.h>
#include <Settings.h>
#include <MiLightHttpServer.h>
#include <MiLightRadioConfig.h>
#include <string.h>
#include <TokenIterator.h>
#include <AboutHelper.h>
#include <GroupAlias.h>
#include <ProjectFS.h>
#include <StreamUtils.h>

#include <index.html.gz.h>
#include <bundle.css.gz.h>
#include <bundle.js.gz.h>
#include <BackupManager.h>
#include <DebugSerial.h>

#ifdef ESP32
#  include <Update.h>
#endif

using namespace std::placeholders;

// The page names the bundles, so browsers must ask for it again after a firmware update. The bundle
// URLs contain a hash of the content, so what they serve never changes.
static const char CACHE_CONTROL_PAGE[] = "no-cache";
static const char CACHE_CONTROL_BUNDLE[] = "public, max-age=31536000";

void MiLightHttpServer::begin() {
  server.buildHandler("/").onSimple(
    HTTP_GET,
    std::bind(
      &MiLightHttpServer::handleServe_P, this, index_html_gz, index_html_gz_len, "text/html", CACHE_CONTROL_PAGE
    )
  );

  server.buildHandler(bundle_css_filename)
    .onSimple(
      HTTP_GET,
      std::bind(
        &MiLightHttpServer::handleServe_P, this, bundle_css_gz, bundle_css_gz_len, "text/css", CACHE_CONTROL_BUNDLE
      )
    );

  server.buildHandler(bundle_js_filename)
    .onSimple(
      HTTP_GET,
      std::bind(
        &MiLightHttpServer::handleServe_P,
        this,
        bundle_js_gz,
        bundle_js_gz_len,
        "application/javascript",
        CACHE_CONTROL_BUNDLE
      )
    );

  server.buildHandler("/settings")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::serveSettings, this))
    .on(HTTP_PUT, std::bind(&MiLightHttpServer::handleUpdateSettings, this, _1))
    .on(
      HTTP_POST,
      std::bind(&MiLightHttpServer::handleUpdateSettingsPost, this, _1),
      std::bind(&MiLightHttpServer::handleUpdateFile, this, SETTINGS_UPLOAD_FILE)
    );

  server.buildHandler("/backup")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleCreateBackup, this, _1))
    .on(
      HTTP_POST,
      std::bind(&MiLightHttpServer::handleRestoreBackup, this, _1),
      std::bind(&MiLightHttpServer::handleUpdateFile, this, BACKUP_FILE)
    );

  server.buildHandler("/remote_configs").on(HTTP_GET, std::bind(&MiLightHttpServer::handleGetRadioConfigs, this, _1));

  server.buildHandler("/gateway_traffic").on(HTTP_GET, std::bind(&MiLightHttpServer::handleListenGateway, this, _1));
  server.buildHandler("/gateway_traffic/:type")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleListenGateway, this, _1));

  server.buildHandler("/gateways/:device_id/:type/:group_id")
    .on(HTTP_PUT, std::bind(&MiLightHttpServer::handleUpdateGroup, this, _1))
    .on(HTTP_POST, std::bind(&MiLightHttpServer::handleUpdateGroup, this, _1))
    .on(HTTP_DELETE, std::bind(&MiLightHttpServer::handleDeleteGroup, this, _1))
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleGetGroup, this, _1));

  server.buildHandler("/gateways/:device_alias")
    .on(HTTP_PUT, std::bind(&MiLightHttpServer::handleUpdateGroupAlias, this, _1))
    .on(HTTP_POST, std::bind(&MiLightHttpServer::handleUpdateGroupAlias, this, _1))
    .on(HTTP_DELETE, std::bind(&MiLightHttpServer::handleDeleteGroupAlias, this, _1))
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleGetGroupAlias, this, _1));

  server.buildHandler("/gateways")
    .onSimple(HTTP_GET, std::bind(&MiLightHttpServer::handleListGroups, this))
    .on(HTTP_PUT, std::bind(&MiLightHttpServer::handleBatchUpdateGroups, this, _1));

  server.buildHandler("/transitions/:id")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleGetTransition, this, _1))
    .on(HTTP_DELETE, std::bind(&MiLightHttpServer::handleDeleteTransition, this, _1));

  server.buildHandler("/transitions")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleListTransitions, this, _1))
    .on(HTTP_POST, std::bind(&MiLightHttpServer::handleCreateTransition, this, _1));

  server.buildHandler("/raw_commands/:type").on(HTTP_ANY, std::bind(&MiLightHttpServer::handleSendRaw, this, _1));

  server.buildHandler("/about").on(HTTP_GET, std::bind(&MiLightHttpServer::handleAbout, this, _1));

  server.buildHandler("/system").on(HTTP_POST, std::bind(&MiLightHttpServer::handleSystemPost, this, _1));

  server.buildHandler("/aliases")
    .on(HTTP_GET, std::bind(&MiLightHttpServer::handleListAliases, this, _1))
    .on(HTTP_POST, std::bind(&MiLightHttpServer::handleCreateAlias, this, _1));

  server.buildHandler("/aliases.bin")
    .on(
      HTTP_GET,
      [this](RequestContext& request) {
        if (!serveFile(ALIASES_FILE, APPLICATION_OCTET_STREAM)) {
          request.response.setCode(404);
          request.response.json[F("error")] = F("Aliases file not found");
        }
      }
    )
    .on(HTTP_DELETE, std::bind(&MiLightHttpServer::handleDeleteAliases, this, _1))
    .on(
      HTTP_POST,
      std::bind(&MiLightHttpServer::handleUploadAliases, this, _1),
      std::bind(&MiLightHttpServer::handleUpdateFile, this, ALIASES_UPLOAD_FILE)
    );

  server.buildHandler("/aliases/:id")
    .on(HTTP_PUT, std::bind(&MiLightHttpServer::handleUpdateAlias, this, _1))
    .on(HTTP_DELETE, std::bind(&MiLightHttpServer::handleDeleteAlias, this, _1));

  server.buildHandler("/mqtt/sync").on(HTTP_POST, [this](RequestContext& request) { handleSyncMqtt(request); });

  // The library's OTA handlers restart the device themselves, so bulb state is saved up front.
  // Nothing else runs until the upload is over, so there is no later state to lose.
  server.buildHandler("/firmware").on(HTTP_POST, RichHttpConfig::OtaSuccessHandlerFn, [this](RequestContext& request) {
    if (server.upload().status == UPLOAD_FILE_START) {
      stateStore->flushAll();
    }
    RichHttpConfig::OtaHandlerFn(request);
  });

  server.clearBuilders();

  // set up web socket server
  wsServer.onEvent([this](uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    handleWsEvent(num, type, payload, length);
  });
  wsServer.begin();

  server.begin();
}

void MiLightHttpServer::onAbout(AboutHandler handler) {
  this->aboutHandler = handler;
}

void MiLightHttpServer::handleClient() {
  // An upload counts only for the request that carried it
  completedUpload = nullptr;
  server.handleClient();
  wsServer.loop();
}

WiFiClient MiLightHttpServer::client() {
  return server.client();
}

void MiLightHttpServer::on(const char* path, HTTPMethod method, THandlerFunction handler) {
  server.on(path, method, handler);
}

void MiLightHttpServer::handleSystemPost(RequestContext& request) {
  JsonObject requestBody = request.getJsonBody().as<JsonObject>();

  bool handled = false;

  if (requestBody.containsKey(GroupStateFieldNames::COMMAND)) {
    if (requestBody[GroupStateFieldNames::COMMAND] == "restart") {
      DebugSerial.println(F("Restarting..."));
      server.send_P(200, TEXT_PLAIN, PSTR("{\"success\": true}"));

      delay(100);

      stateStore->flushAll();
      ESP.restart();

      handled = true;
    }
    else if (requestBody[GroupStateFieldNames::COMMAND] == "clear_wifi_config") {
      DebugSerial.println(F("Resetting Wifi and then Restarting..."));

      // Credentials also live in /config.json; erasing only the SDK store would reconnect
      // to the same network on the next boot instead of opening the config portal. The static
      // IP belongs to the old network too and would strand the hub on a different subnet.
      settings.wifiSsid = "";
      settings.wifiPassword = "";
      settings.wifiSsidSecondary = "";
      settings.wifiPasswordSecondary = "";
      settings.wifiStaticIP = "";
      settings.wifiStaticIPGateway = "";
      settings.wifiStaticIPNetmask = "";
      settings.wifiDns = "";

      if (!settings.save()) {
        // Restarting now would join the same network again
        Settings::load(settings);
        request.response.setCode(500);
        request.response.json[F("success")] = false;
        request.response.json[F("error")] = F("failed to save settings");
        return;
      }
      server.send_P(200, TEXT_PLAIN, PSTR("{\"success\": true}"));

      delay(100);
#ifdef ESP8266
      ESP.eraseConfig();
#elif defined(ESP32)
      DebugSerial.println(F("Wifi reset..."));
      WiFi.disconnect(true, true);
      delay(1000);
#endif
      delay(100);
      stateStore->flushAll();
      ESP.restart();

      handled = true;
    }
  }

  if (handled) {
    request.response.json["success"] = true;
  }
  else {
    request.response.json["success"] = false;
    request.response.json["error"] = "Unhandled command";
    request.response.setCode(400);
  }
}

void MiLightHttpServer::serveSettings() {
  // config.json on disk has plaintext passwords; redact before sending to client
  File f = ProjectFS.open(SETTINGS_FILE, "r");
  if (!f) {
    server.send(500, APPLICATION_JSON, F("{\"error\":\"Failed to open settings\"}"));
    return;
  }

  JsonDocument doc;
  deserializeJson(doc, f);
  f.close();

  static const char* passwordKeys[] = {"admin_password", "mqtt_password", "wifi_password", "wifi_password_secondary"};
  for (const char* key : passwordKeys) {
    if (doc.containsKey(key) && doc[key].as<String>().length() > 0) {
      doc[key] = "***";
    }
  }

  String response;
  serializeJson(doc, response);
  server.send(200, APPLICATION_JSON, response);
}

void MiLightHttpServer::onSettingsSaved(SettingsSavedHandler handler) {
  this->settingsSavedHandler = handler;
}

void MiLightHttpServer::onGroupDeleted(GroupDeletedHandler handler) {
  this->groupDeletedHandler = handler;
}

void MiLightHttpServer::handleAbout(RequestContext& request) {
  AboutHelper::generateAboutObject(request.response.json);

  if (this->aboutHandler) {
    this->aboutHandler(request.response.json);
  }

  JsonObject queueStats = request.response.json["queue_stats"].to<JsonObject>();
  queueStats[F("length")] = packetSender->queueLength();
  queueStats[F("dropped_packets")] = packetSender->droppedPackets();
}

void MiLightHttpServer::handleGetRadioConfigs(RequestContext& request) {
  JsonArray arr = request.response.json.to<JsonArray>();

  for (size_t i = 0; i < MiLightRemoteConfig::NUM_REMOTES; i++) {
    const MiLightRemoteConfig* config = MiLightRemoteConfig::ALL_REMOTES[i];
    arr.add(config->name);
  }
}

bool MiLightHttpServer::serveFile(const char* file, const char* contentType) {
  if (ProjectFS.exists(file)) {
    File f = ProjectFS.open(file, "r");
    server.streamFile(f, contentType);
    f.close();
    return true;
  }

  return false;
}

// filename must be a temporary file: the request handler decides, through takeUpload(), what
// happens to it. After an error updateFile stays closed, so the upload never counts as complete.
void MiLightHttpServer::handleUpdateFile(const char* filename) {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    completedUpload = nullptr;
    updateFile = ProjectFS.open(filename, "w");
    if (!updateFile) {
      DebugSerial.printf("Opening %s failed\n", filename);
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (updateFile && updateFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
      DebugSerial.printf("Writing %s failed\n", filename);
      updateFile.close();
    }
  }
  else if (upload.status == UPLOAD_FILE_END) {
    if (updateFile) {
      updateFile.close();

      // A full filesystem may only show when the file is closed, so check the stored size
      File stored = ProjectFS.open(filename, "r");
      if (stored && stored.size() == upload.totalSize) {
        completedUpload = filename;
        completedUploadPort = server.client().remotePort();
      }
      stored.close();
    }
  }
  else if (upload.status == UPLOAD_FILE_ABORTED) {
    // Can also follow UPLOAD_FILE_END. The request handler does not run after this.
    completedUpload = nullptr;
    updateFile.close();
    ProjectFS.remove(filename);
  }
}

bool MiLightHttpServer::takeUpload(const char* filename) {
  // The server can drop a request after its upload completed, without calling any handler. The
  // connection is closed then, so the port tells that upload from one made by this request.
  const bool complete = completedUpload != nullptr && strcmp(completedUpload, filename) == 0 &&
    completedUploadPort == server.client().remotePort();
  completedUpload = nullptr;

  if (!complete) {
    updateFile.close();
    if (ProjectFS.exists(filename)) {
      ProjectFS.remove(filename);
    }
  }
  return complete;
}

void MiLightHttpServer::handleUpdateSettings(RequestContext& request) {
  JsonObject parsedSettings = request.getJsonBody().as<JsonObject>();

  if (!parsedSettings.isNull()) {
    String error = settings.patch(parsedSettings);
    if (error.length() > 0) {
      request.response.setCode(400);
      request.response.json[F("success")] = false;
      request.response.json[F("error")] = error;
      return;
    }
    saveSettings(request);
  }
}

void MiLightHttpServer::handleUpdateSettingsPost(RequestContext& request) {
  String error;

  if (!takeUpload(SETTINGS_UPLOAD_FILE)) {
    error = F("no settings file received, or it could not be stored");
  }
  else {
    // If the file came from GET /settings its passwords are "***": replaceFrom() keeps the
    // current ones for those and writes the real values to disk.
    File file = ProjectFS.open(SETTINGS_UPLOAD_FILE, "r");
    error = settings.replaceFrom(file);
    file.close();
    ProjectFS.remove(SETTINGS_UPLOAD_FILE);
  }

  if (error.length() > 0) {
    request.response.setCode(400);
    request.response.json[F("success")] = false;
    request.response.json[F("error")] = error;
    return;
  }

  if (this->settingsSavedHandler) {
    this->settingsSavedHandler();
  }

  request.response.json["success"] = true;
}

void MiLightHttpServer::handleFirmwarePost() {
  server.sendHeader("Connection", "close");
  // Removed wildcard CORS — prevents cross-origin firmware upload from malicious websites

  if (Update.hasError()) {
    server.send_P(
      500,
      TEXT_PLAIN,
      PSTR("Failed updating firmware. Check serial logs for more information. You may need to re-flash the device.")
    );
  }
  else {
    server.send_P(200, TEXT_PLAIN, PSTR("Success. Device will now reboot."));
  }

  delay(1000);

  ESP.restart();
}

void MiLightHttpServer::handleFirmwareUpload() {
#ifdef ESP8266
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    WiFiUDP::stopAll();
    uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(maxSketchSpace)) { //start with max available size
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) { //true to set the size to the current progress
    }
    else {
      Update.printError(Serial);
    }
  }
  yield();
#elif defined(ESP32)
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    DebugSerial.printf("Update: %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) { // start with max available size
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) { // true to set the size to the current progress
      DebugSerial.println("Update Success: Will reboot after response.");
    }
    else {
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    DebugSerial.println("Update was aborted");
  }
  delay(0);
#endif
}


void MiLightHttpServer::handleListenGateway(RequestContext& request) {
  bool listenAll = !request.pathVariables.hasBinding("type");
  size_t configIx = 0;
  std::shared_ptr<MiLightRadio> radio = NULL;
  const MiLightRemoteConfig* remoteConfig = NULL;
  const MiLightRemoteConfig* tmpRemoteConfig = NULL;

  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH];

  if (!listenAll) {
    String strType(request.pathVariables.get("type"));
    tmpRemoteConfig = MiLightRemoteConfig::fromType(strType);

    if (tmpRemoteConfig == NULL) {
      request.response.setCode(400);
      request.response.json["error"] = "Unknown device type supplied";
      return;
    }

    milightClient->prepare(tmpRemoteConfig, 0, 0);
    radio = radios->switchRadio(tmpRemoteConfig);
  }

  unsigned long listenStart = millis();
  while (remoteConfig == NULL) {
    if (!server.client().connected()) {
      return;
    }
    if (millis() - listenStart > 30000) {
      request.response.setCode(408);
      request.response.json[F("error")] = F("Timeout waiting for packet");
      return;
    }

    if (listenAll) {
      radio = radios->switchRadio(configIx++ % radios->getNumRadios());
    }
    else {
      radio->configure();
    }

    if (radios->available()) {
      size_t packetLen = radios->read(packet);
      if (packetLen > 0) {
        remoteConfig = MiLightRemoteConfig::fromReceivedPacket(radio->config(), packet, packetLen);
      }
    }

    yield();
  }

  char responseBody[384];
  char* responseBuffer = responseBody;

  responseBuffer += sprintf_P(
    responseBuffer,
    PSTR("\n%s packet received (%d bytes):\n"),
    remoteConfig->name,
    remoteConfig->packetFormatter->getPacketLength()
  );
  remoteConfig->packetFormatter->format(packet, responseBuffer);

  request.response.json["packet_info"] = responseBody;
}

void MiLightHttpServer::sendGroupState(bool allowAsync, BulbId& bulbId, RichHttp::Response& response) {
  bool blockOnQueue = server.arg("blockOnQueue").equalsIgnoreCase("true");
  bool normalizedFormat = server.arg("fmt").equalsIgnoreCase("normalized");

  // Wait for packet queue to flush out.  State will not have been updated before that.
  // Bit hacky to call loop outside of main loop, but should be fine.
  while (blockOnQueue && packetSender->isSending()) {
    packetSender->loop();
    yield();
  }

  JsonObject obj = response.json.to<JsonObject>();
  GroupState* state = stateStore->get(bulbId);

  if (blockOnQueue || allowAsync) {
    if (state == nullptr) {
      obj[F("error")] = F("not found");
      response.setCode(404);
    }
    else {
      state->applyState(obj, bulbId, normalizedFormat ? NORMALIZED_GROUP_STATE_FIELDS : settings.groupStateFields);
    }
  }
  else {
    obj[F("success")] = true;
  }
}

void MiLightHttpServer::_handleGetGroup(bool allowAsync, BulbId bulbId, RequestContext& request) {
  sendGroupState(allowAsync, bulbId, request.response);
}

void MiLightHttpServer::handleGetGroupAlias(RequestContext& request) {
  const String alias = request.pathVariables.get("device_alias");

  auto it = settings.groupIdAliases.find(alias);

  if (it == settings.groupIdAliases.end()) {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Device alias not found");
    return;
  }

  _handleGetGroup(true, it->second.bulbId, request);
}

void MiLightHttpServer::handleGetGroup(RequestContext& request) {
  const String _deviceId = request.pathVariables.get(GroupStateFieldNames::DEVICE_ID);
  uint8_t _groupId = atoi(request.pathVariables.get(GroupStateFieldNames::GROUP_ID));
  const MiLightRemoteConfig* _remoteType = MiLightRemoteConfig::fromType(request.pathVariables.get("type"));

  if (_remoteType == NULL) {
    char buffer[40];
    sprintf_P(buffer, PSTR("Unknown device type\n"));
    request.response.setCode(400);
    request.response.json["error"] = buffer;
    return;
  }

  BulbId bulbId(parseInt<uint16_t>(_deviceId), _groupId, _remoteType->type);
  _handleGetGroup(true, bulbId, request);
}

void MiLightHttpServer::handleDeleteGroup(RequestContext& request) {
  const char* _deviceId = request.pathVariables.get("device_id");
  uint8_t _groupId = atoi(request.pathVariables.get(GroupStateFieldNames::GROUP_ID));
  const MiLightRemoteConfig* _remoteType = MiLightRemoteConfig::fromType(request.pathVariables.get("type"));

  if (_remoteType == NULL) {
    char buffer[40];
    sprintf_P(buffer, PSTR("Unknown device type\n"));
    request.response.setCode(400);
    request.response.json["error"] = buffer;
    return;
  }

  BulbId bulbId(parseInt<uint16_t>(_deviceId), _groupId, _remoteType->type);
  _handleDeleteGroup(bulbId, request);
}

void MiLightHttpServer::handleDeleteGroupAlias(RequestContext& request) {
  const String alias = request.pathVariables.get("device_alias");

  auto it = settings.groupIdAliases.find(alias);

  if (it == settings.groupIdAliases.end()) {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Device alias not found");
    return;
  }

  _handleDeleteGroup(it->second.bulbId, request);
}

void MiLightHttpServer::_handleDeleteGroup(BulbId bulbId, RequestContext& request) {
  stateStore->clear(bulbId);

  if (groupDeletedHandler != NULL) {
    this->groupDeletedHandler(bulbId);
  }

  request.response.json["success"] = true;
}

void MiLightHttpServer::handleUpdateGroupAlias(RequestContext& request) {
  const String alias = request.pathVariables.get("device_alias");

  auto it = settings.groupIdAliases.find(alias);

  if (it == settings.groupIdAliases.end()) {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Device alias not found");
    return;
  }

  BulbId& bulbId = it->second.bulbId;
  const MiLightRemoteConfig* config = MiLightRemoteConfig::fromType(bulbId.deviceType);

  if (config == NULL) {
    char buffer[40];
    snprintf_P(buffer, sizeof(buffer), PSTR("Unknown device type: %d"), static_cast<int>(bulbId.deviceType));
    request.response.setCode(400);
    request.response.json["error"] = buffer;
    return;
  }

  milightClient->prepare(config, bulbId.deviceId, bulbId.groupId);
  handleRequest(request.getJsonBody().as<JsonObject>());
  sendGroupState(false, bulbId, request.response);
}

void MiLightHttpServer::handleUpdateGroup(RequestContext& request) {
  JsonObject reqObj = request.getJsonBody().as<JsonObject>();

  String _deviceIds = request.pathVariables.get(GroupStateFieldNames::DEVICE_ID);
  String _groupIds = request.pathVariables.get(GroupStateFieldNames::GROUP_ID);
  String _remoteTypes = request.pathVariables.get("type");
  const size_t MAX_PATH_VAR = 64;
  if (
    _deviceIds.length() >= MAX_PATH_VAR || _groupIds.length() >= MAX_PATH_VAR || _remoteTypes.length() >= MAX_PATH_VAR
  ) {
    request.response.setCode(400);
    request.response.json[F("error")] = F("Path variable too long");
    return;
  }
  char deviceIds[MAX_PATH_VAR];
  char groupIds[MAX_PATH_VAR];
  char remoteTypes[MAX_PATH_VAR];
  strcpy(remoteTypes, _remoteTypes.c_str());
  strcpy(groupIds, _groupIds.c_str());
  strcpy(deviceIds, _deviceIds.c_str());

  TokenIterator deviceIdItr(deviceIds, _deviceIds.length());
  TokenIterator groupIdItr(groupIds, _groupIds.length());
  TokenIterator remoteTypesItr(remoteTypes, _remoteTypes.length());

  BulbId foundBulbId;
  size_t groupCount = 0;

  while (remoteTypesItr.hasNext()) {
    const char* _remoteType = remoteTypesItr.nextToken();
    const MiLightRemoteConfig* config = MiLightRemoteConfig::fromType(_remoteType);

    if (config == NULL) {
      char buffer[40];
      snprintf_P(buffer, sizeof(buffer), PSTR("Unknown device type: %s"), _remoteType);
      request.response.setCode(400);
      request.response.json["error"] = buffer;
      return;
    }

    deviceIdItr.reset();
    while (deviceIdItr.hasNext()) {
      const uint16_t deviceId = parseInt<uint16_t>(deviceIdItr.nextToken());

      groupIdItr.reset();
      while (groupIdItr.hasNext()) {
        const uint8_t groupId = atoi(groupIdItr.nextToken());

        milightClient->prepare(config, deviceId, groupId);
        handleRequest(reqObj);
        foundBulbId = BulbId(deviceId, groupId, config->type);
        groupCount++;
      }
    }
  }

  if (groupCount == 1) {
    sendGroupState(false, foundBulbId, request.response);
  }
  else {
    request.response.json["success"] = true;
  }
}

void MiLightHttpServer::handleRequest(const JsonObject& request) {
  milightClient->setRepeatsOverride(settings.httpRepeatFactor * settings.packetRepeats);
  milightClient->update(request);
  milightClient->clearRepeatsOverride();
}

void MiLightHttpServer::handleSendRaw(RequestContext& request) {
  JsonObject requestBody = request.getJsonBody().as<JsonObject>();
  const MiLightRemoteConfig* config = MiLightRemoteConfig::fromType(request.pathVariables.get("type"));

  if (config == NULL) {
    char buffer[50];
    snprintf_P(buffer, sizeof(buffer), PSTR("Unknown device type: %s"), request.pathVariables.get("type"));
    request.response.setCode(400);
    request.response.json["error"] = buffer;
    return;
  }

  uint8_t packet[MILIGHT_MAX_PACKET_LENGTH];
  const String& hexPacket = requestBody["packet"];
  hexStrToBytes<uint8_t>(hexPacket.c_str(), hexPacket.length(), packet, MILIGHT_MAX_PACKET_LENGTH);

  size_t numRepeats = settings.packetRepeats;
  if (requestBody.containsKey("num_repeats")) {
    numRepeats = requestBody["num_repeats"];
  }

  packetSender->enqueue(packet, config, numRepeats);

  // To make this response synchronous, wait for packet to be flushed
  while (packetSender->isSending()) {
    packetSender->loop();
    yield();
  }

  request.response.json["success"] = true;
}

void MiLightHttpServer::handleWsEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      if (numWsClients > 0) {
        numWsClients--;
      }
      break;

    case WStype_CONNECTED:
      numWsClients++;
      break;

    default:
      DebugSerial.printf("Unhandled websocket event: %d\n", static_cast<uint8_t>(type));
      break;
  }
}

void MiLightHttpServer::handlePacketSent(
  uint8_t* packet, const MiLightRemoteConfig& config, const BulbId& bulbId, const JsonObject& result
) {
  if (numWsClients > 0) {
    JsonDocument output;

    output[F("t")] = F("packet");
    output[F("u")].set(result);

    JsonObject device = output[F("d")].to<JsonObject>();
    device[F("di")] = bulbId.deviceId;
    device[F("gi")] = bulbId.groupId;
    device[F("rt")] = MiLightRemoteTypeHelpers::remoteTypeToString(bulbId.deviceType);

    JsonArray responsePacket = output[F("p")].to<JsonArray>();
    for (size_t i = 0; i < config.packetFormatter->getPacketLength(); ++i) {
      responsePacket.add(packet[i]);
    }

    const GroupState* bulbState = this->stateStore->get(bulbId);
    if (bulbState != nullptr) {
      JsonObject state = output[F("s")].to<JsonObject>();
      bulbState->applyState(state, bulbId, NORMALIZED_GROUP_STATE_FIELDS);
    }

    char responseBuffer[512];
    serializeJson(output, responseBuffer, sizeof(responseBuffer));
    wsServer.broadcastTXT(reinterpret_cast<uint8_t*>(responseBuffer));
  }
}

void MiLightHttpServer::handleServe_P(
  const char* data, size_t length, const char* contentType, const char* cacheControl
) {
  const size_t CHUNK_SIZE = 4096;

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", cacheControl);
  server.send(200, contentType);

  WiFiClient client = server.client();

  size_t remaining = length;
  while (remaining > 0) {
    size_t chunk = remaining > CHUNK_SIZE ? CHUNK_SIZE : remaining;

    // Send chunk size in hexadecimal format
    client.printf("%X\r\n", chunk);

    // Send chunk data
    client.write_P(data, chunk);
    client.print("\r\n");

    data += chunk;
    remaining -= chunk;
  }

  // Send the terminal chunk
  client.print("0\r\n\r\n");
  client.stop();
}

void MiLightHttpServer::handleGetTransition(RequestContext& request) {
  size_t id = atoi(request.pathVariables.get("id"));
  auto transition = transitions.getTransition(id);

  if (transition == nullptr) {
    request.response.setCode(404);
    request.response.json["error"] = "Not found";
  }
  else {
    JsonObject response = request.response.json.to<JsonObject>();
    transition->serialize(response);
  }
}

void MiLightHttpServer::handleDeleteTransition(RequestContext& request) {
  size_t id = atoi(request.pathVariables.get("id"));
  bool success = transitions.deleteTransition(id);

  if (success) {
    request.response.json["success"] = true;
  }
  else {
    request.response.setCode(404);
    request.response.json["error"] = "Not found";
  }
}

void MiLightHttpServer::handleListTransitions(RequestContext& request) {
  auto current = transitions.getTransitions();
  JsonArray transitions = request.response.json.to<JsonObject>()[F("transitions")].to<JsonArray>();

  while (current != nullptr) {
    JsonObject json = transitions.add<JsonObject>();
    current->data->serialize(json);
    current = current->next;
  }
}

void MiLightHttpServer::handleCreateTransition(RequestContext& request) {
  JsonObject body = request.getJsonBody().as<JsonObject>();

  if (
    !body.containsKey(GroupStateFieldNames::DEVICE_ID) || !body.containsKey(GroupStateFieldNames::GROUP_ID) ||
    (!body.containsKey(F("remote_type")) && !body.containsKey(GroupStateFieldNames::DEVICE_TYPE))
  ) {
    char buffer[200];
    sprintf_P(buffer, PSTR("Must specify required keys: device_id, group_id, device_type"));

    request.response.setCode(400);
    request.response.json[F("error")] = buffer;
    return;
  }

  const String _deviceId = body[GroupStateFieldNames::DEVICE_ID];
  uint8_t _groupId = body[GroupStateFieldNames::GROUP_ID];
  const MiLightRemoteConfig* _remoteType = nullptr;

  if (body.containsKey(GroupStateFieldNames::DEVICE_TYPE)) {
    _remoteType = MiLightRemoteConfig::fromType(body[GroupStateFieldNames::DEVICE_TYPE].as<const char*>());
  }
  else if (body.containsKey(F("remote_type"))) {
    _remoteType = MiLightRemoteConfig::fromType(body[F("remote_type")].as<const char*>());
  }

  if (_remoteType == nullptr) {
    char buffer[40];
    sprintf_P(buffer, PSTR("Unknown device type\n"));
    request.response.setCode(400);
    request.response.json[F("error")] = buffer;
    return;
  }

  milightClient->prepare(_remoteType, parseInt<uint16_t>(_deviceId), _groupId);

  if (milightClient->handleTransition(request.getJsonBody().as<JsonObject>(), request.response.json)) {
    request.response.json[F("success")] = true;
  }
  else {
    request.response.setCode(400);
  }
}

void MiLightHttpServer::handleListAliases(RequestContext& request) {
  size_t page = request.server.hasArg("page") ? request.server.arg("page").toInt() : 1;

  // at least 1 per page
  size_t perPage = request.server.hasArg("page_size") ? request.server.arg("page_size").toInt() : DEFAULT_PAGE_SIZE;
  perPage = perPage > 0 ? perPage : 1;

  size_t numPages = settings.groupIdAliases.empty() ? 1 : (settings.groupIdAliases.size() + perPage - 1) / perPage;

  // check bounds
  if (page < 1 || page > numPages) {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Page out of bounds");
    request.response.json[F("page")] = page;
    request.response.json[F("num_pages")] = numPages;
    return;
  }

  JsonArray aliases = request.response.json.to<JsonObject>()[F("aliases")].to<JsonArray>();
  request.response.json[F("page")] = page;
  request.response.json[F("count")] = settings.groupIdAliases.size();
  request.response.json[F("num_pages")] = numPages;

  // Skip iterator to start of page
  auto it = settings.groupIdAliases.begin();
  size_t offset = (page - 1) * perPage;
  if (offset > settings.groupIdAliases.size()) {
    offset = settings.groupIdAliases.size();
  }
  std::advance(it, offset);

  for (size_t i = 0; i < perPage && it != settings.groupIdAliases.end(); i++, it++) {
    JsonObject alias = aliases.add<JsonObject>();
    alias[F("alias")] = it->first;
    alias[F("id")] = it->second.id;

    const BulbId& bulbId = it->second.bulbId;
    alias[F("device_id")] = bulbId.deviceId;
    alias[F("group_id")] = bulbId.groupId;
    alias[F("device_type")] = MiLightRemoteTypeHelpers::remoteTypeToString(bulbId.deviceType);
  }
}

// Checks the alias name and device type of a request to create or update an alias. current is the
// alias being updated, or end() for a new one. Returns the first error, or an empty string.
static String validateAliasRequest(
  const Settings& settings, JsonObject body, std::map<String, GroupAlias>::const_iterator current
) {
  if (body.containsKey(F("alias"))) {
    const char* name = body[F("alias")].as<const char*>();

    if (!GroupAlias::isValidName(name)) {
      char buffer[60];
      snprintf_P(buffer, sizeof(buffer), PSTR("alias must be a string of 1 to %d bytes"), MAX_ALIAS_LEN);
      return buffer;
    }

    std::map<String, GroupAlias>::const_iterator existing = settings.groupIdAliases.find(name);
    if (existing != settings.groupIdAliases.end() && existing != current) {
      return String(F("Alias already exists: ")) + name;
    }
  }

  if (
    body.containsKey(GroupStateFieldNames::DEVICE_TYPE) &&
    MiLightRemoteTypeHelpers::remoteTypeFromString(body[GroupStateFieldNames::DEVICE_TYPE].as<const char*>()) ==
      REMOTE_TYPE_UNKNOWN
  ) {
    return F("Unknown device type");
  }

  return String();
}

void MiLightHttpServer::handleCreateAlias(RequestContext& request) {
  JsonObject body = request.getJsonBody().as<JsonObject>();

  if (
    !body.containsKey(F("alias")) || !body.containsKey(GroupStateFieldNames::DEVICE_ID) ||
    !body.containsKey(GroupStateFieldNames::GROUP_ID) || !body.containsKey(GroupStateFieldNames::DEVICE_TYPE)
  ) {
    char buffer[200];
    sprintf_P(buffer, PSTR("Must specify required keys: alias, device_id, group_id, device_type"));

    request.response.setCode(400);
    request.response.json[F("error")] = buffer;
    return;
  }

  const String error = validateAliasRequest(settings, body, settings.groupIdAliases.end());
  if (error.length() > 0) {
    request.response.setCode(400);
    request.response.json[F("error")] = error;
    return;
  }

  const String alias = body[F("alias")].as<const char*>();
  const uint16_t deviceId = body[GroupStateFieldNames::DEVICE_ID];
  const uint8_t groupId = body[GroupStateFieldNames::GROUP_ID];
  const MiLightRemoteType deviceType =
    MiLightRemoteTypeHelpers::remoteTypeFromString(body[GroupStateFieldNames::DEVICE_TYPE].as<const char*>());

  settings.addAlias(alias.c_str(), BulbId(deviceId, groupId, deviceType));
  saveSettings(request);
  request.response.json[F("id")] = settings.groupIdAliases[alias].id;
}

void MiLightHttpServer::handleDeleteAlias(RequestContext& request) {
  const size_t id = atoi(request.pathVariables.get("id"));

  if (settings.deleteAlias(id)) {
    saveSettings(request);
  }
  else {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Alias not found");
    return;
  }
}

void MiLightHttpServer::handleUpdateAlias(RequestContext& request) {
  const size_t id = atoi(request.pathVariables.get("id"));
  auto alias = settings.findAliasById(id);

  if (alias == settings.groupIdAliases.end()) {
    request.response.setCode(404);
    request.response.json[F("error")] = F("Alias not found");
    return;
  }
  else {
    JsonObject body = request.getJsonBody().as<JsonObject>();

    const String error = validateAliasRequest(settings, body, alias);
    if (error.length() > 0) {
      request.response.setCode(400);
      request.response.json[F("error")] = error;
      return;
    }

    GroupAlias updatedAlias(alias->second);

    if (body.containsKey(F("alias"))) {
      strncpy(updatedAlias.alias, body[F("alias")].as<const char*>(), MAX_ALIAS_LEN);
      updatedAlias.alias[MAX_ALIAS_LEN] = 0;
    }

    if (body.containsKey(GroupStateFieldNames::DEVICE_ID)) {
      updatedAlias.bulbId.deviceId = body[GroupStateFieldNames::DEVICE_ID];
    }

    if (body.containsKey(GroupStateFieldNames::GROUP_ID)) {
      updatedAlias.bulbId.groupId = body[GroupStateFieldNames::GROUP_ID];
    }

    if (body.containsKey(GroupStateFieldNames::DEVICE_TYPE)) {
      updatedAlias.bulbId.deviceType =
        MiLightRemoteTypeHelpers::remoteTypeFromString(body[GroupStateFieldNames::DEVICE_TYPE].as<const char*>());
    }

    // If alias was updated, delete the old mapping
    if (strcmp(alias->second.alias, updatedAlias.alias) != 0) {
      settings.deleteAlias(id);
    }

    settings.groupIdAliases[updatedAlias.alias] = updatedAlias;
    saveSettings(request);
  }
}

void MiLightHttpServer::handleDeleteAliases(RequestContext& request) {
  // buffer current aliases so we can mark them all as deleted
  std::vector<GroupAlias> aliases;
  for (auto& alias : settings.groupIdAliases) {
    aliases.push_back(alias.second);
  }

  ProjectFS.remove(ALIASES_FILE);
  Settings::load(settings);

  // mark all aliases as deleted
  for (auto& alias : aliases) {
    settings.deletedGroupIdAliases[alias.bulbId.getCompactId()] = alias.bulbId;
  }

  if (this->settingsSavedHandler) {
    this->settingsSavedHandler();
  }

  request.response.json[F("success")] = true;
}

void MiLightHttpServer::handleUploadAliases(RequestContext& request) {
  const __FlashStringHelper* error = nullptr;

  if (!takeUpload(ALIASES_UPLOAD_FILE)) {
    error = F("no aliases file received, or it could not be stored");
  }
  else {
    File file = ProjectFS.open(ALIASES_UPLOAD_FILE, "r");
    ReadBufferingStream bufferedReader{file, 64};
    const bool valid = GroupAlias::isValidFile(bufferedReader);
    file.close();

    if (!valid) {
      error = F("not a complete aliases file");
    }
    else if (!ProjectFS.rename(ALIASES_UPLOAD_FILE, ALIASES_FILE)) {
      error = F("the aliases file could not be stored");
    }
  }

  if (error != nullptr) {
    ProjectFS.remove(ALIASES_UPLOAD_FILE);
    request.response.setCode(400);
    request.response.json[F("success")] = false;
    request.response.json[F("error")] = error;
    return;
  }

  handleUpdateAliases(request);
}

void MiLightHttpServer::handleUpdateAliases(RequestContext& request) {
  // buffer current aliases so we can mark any that were removed as deleted
  std::vector<GroupAlias> aliases;
  for (auto& alias : settings.groupIdAliases) {
    aliases.push_back(alias.second);
  }

  Settings::load(settings);

  // mark any aliases that were removed as deleted
  for (auto& alias : aliases) {
    if (settings.groupIdAliases.find(alias.alias) == settings.groupIdAliases.end()) {
      settings.deletedGroupIdAliases[alias.bulbId.getCompactId()] = alias.bulbId;
    }
  }

  saveSettings(request);
}

// Saves and applies the changed settings, and answers the request
void MiLightHttpServer::saveSettings(RequestContext& request) {
  const bool saved = settings.save();
  request.response.json[F("success")] = saved;
  if (!saved) {
    request.response.setCode(500);
    request.response.json[F("error")] = F("could not be stored: the change is lost at the next restart");
  }

  if (this->settingsSavedHandler) {
    this->settingsSavedHandler();
  }
}

void MiLightHttpServer::handleSyncMqtt(RequestContext& request) {
  if (bulbStateUpdater == NULL) {
    request.response.setCode(503);
    request.response.json[F("error")] = F("MQTT not configured");
    return;
  }
  bulbStateUpdater->syncAll();
  request.response.json[F("success")] = true;
}

void MiLightHttpServer::handleRestoreBackup(RequestContext& request) {
  File backupFile;

  if (takeUpload(BACKUP_FILE)) {
    backupFile = ProjectFS.open(BACKUP_FILE, "r");
  }

  if (!backupFile) {
    request.response.setCode(400);
    request.response.json[F("success")] = false;
    request.response.json[F("message")] = F("Failed to open uploaded backup file");
    return;
  }

  auto status = BackupManager::restoreBackup(settings, backupFile);
  backupFile.close();
  ProjectFS.remove(BACKUP_FILE);

  if (status == BackupManager::RestoreStatus::OK) {
    request.response.json[F("success")] = true;
    request.response.json[F("message")] = F("Backup restored successfully");

    // Apply the restored settings like any other settings save (recreates radio/MQTT/state
    // objects; restarts if the WiFi settings changed).
    if (this->settingsSavedHandler) {
      this->settingsSavedHandler();
    }
  }
  else {
    request.response.setCode(400);
    request.response.json[F("success")] = false;

    switch (status) {
      case BackupManager::RestoreStatus::INVALID_JSON:
        request.response.json[F("message")] = F("Invalid backup file: not valid JSON");
        break;
      case BackupManager::RestoreStatus::MISSING_SETTINGS:
        request.response.json[F("message")] = F("Invalid backup file: missing 'settings' key");
        break;
      case BackupManager::RestoreStatus::INVALID_SETTINGS:
        request.response.json[F("message")] = F("Invalid backup file: settings contain invalid values");
        break;
      case BackupManager::RestoreStatus::SAVE_FAILED:
        request.response.json[F("message")] = F("Failed to save the restored settings");
        break;
      default:
        request.response.json[F("message")] = F("Failed to restore backup");
        break;
    }
  }
}

void MiLightHttpServer::handleCreateBackup(RequestContext& request) {
  File backupFile = ProjectFS.open(BACKUP_FILE, "w");

  if (!backupFile) {
    DebugSerial.println(F("Failed to open backup file"));
    request.response.setCode(500);
    request.response.json[F("error")] = F("Failed to open backup file");
    return;
  }

  WriteBufferingStream bufferedStream(backupFile, 64);
  BackupManager::createBackup(settings, bufferedStream);
  bufferedStream.flush();
  backupFile.close();

  backupFile = ProjectFS.open(BACKUP_FILE, "r");
  DebugSerial.printf("Sending backup file of size %d\n", backupFile.size());
  server.streamFile(backupFile, APPLICATION_JSON);

  ProjectFS.remove(BACKUP_FILE);
}


void MiLightHttpServer::handleListGroups() {
  this->stateStore->flush();

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json");

  JsonDocument stateBuffer;
  WiFiClient client = server.client();

  // open array
  server.sendContent("[");

  bool firstGroup = true;
  for (auto& group : settings.groupIdAliases) {
    stateBuffer.clear();

    JsonObject device = stateBuffer[F("device")].to<JsonObject>();

    device[F("alias")] = group.first;
    device[F("id")] = group.second.id;
    device[F("device_id")] = group.second.bulbId.deviceId;
    device[F("group_id")] = group.second.bulbId.groupId;
    device[F("device_type")] = MiLightRemoteTypeHelpers::remoteTypeToString(group.second.bulbId.deviceType);

    GroupState* state = this->stateStore->get(group.second.bulbId);
    JsonObject outputState = stateBuffer[F("state")].to<JsonObject>();

    if (state != nullptr) {
      state->applyState(outputState, group.second.bulbId, NORMALIZED_GROUP_STATE_FIELDS);
    }

    client.printf("%zx\r\n", measureJson(stateBuffer) + (firstGroup ? 0 : 1));

    if (!firstGroup) {
      client.print(',');
    }
    serializeJson(stateBuffer, client);
    client.printf("\r\n");

    firstGroup = false;
    yield();
  }

  // close array
  server.sendContent("]");

  // stop chunked streaming
  server.sendContent("");
  server.client().stop();
}

void MiLightHttpServer::handleBatchUpdateGroups(RequestContext& request) {
  JsonArray body = request.getJsonBody().as<JsonArray>();

  if (body.size() == 0) {
    request.response.setCode(400);
    request.response.json[F("error")] = F("Must specify an array of gateways and updates");
    return;
  }

  // Check every gateway before sending anything, so that a bad request changes nothing
  for (auto update : body) {
    for (auto gateway : update[F("gateways")].as<JsonArray>()) {
      const char* deviceType = gateway[F("device_type")].as<const char*>();

      if (MiLightRemoteTypeHelpers::remoteTypeFromString(deviceType) == REMOTE_TYPE_UNKNOWN) {
        char buffer[60];
        snprintf_P(
          buffer, sizeof(buffer), PSTR("Unknown device type: %s"), deviceType == nullptr ? "(missing)" : deviceType
        );
        request.response.setCode(400);
        request.response.json[F("error")] = buffer;
        return;
      }
    }
  }

  for (auto update : body) {
    JsonArray gateways = update[F("gateways")].as<JsonArray>();
    JsonObject stateUpdate = update[F("update")].as<JsonObject>();

    for (auto gateway : gateways) {
      BulbId bulbId(
        gateway[F("device_id")],
        gateway[F("group_id")],
        MiLightRemoteTypeHelpers::remoteTypeFromString(gateway[F("device_type")].as<const char*>())
      );

      this->milightClient->prepare(bulbId.deviceType, bulbId.deviceId, bulbId.groupId);
      handleRequest(stateUpdate);
      yield();
    }
  }

  request.response.json[F("success")] = true;
}
