/**
 * =============================================================================
 * PROYECTO: Control de Aula - MODO 100% AUTONOMO EN ESP32
 * ARCHIVO: control_aula.ino
 * Firmware principal todo-en-uno para ESP32 DevKit V1 / NodeMCU-32S
 *
 * Arquitectura general:
 *  - Interfaz web completa (inicio de sesion, panel docente, panel admin y
 *    configuracion) alojada en memoria Flash (PROGMEM) comprimida con GZIP.
 *  - Base de datos persistente local en LittleFS (/db.json): aulas, tipos de
 *    espacio, usuarios, horarios automaticos, preferencias y registro de
 * eventos.
 *  - Red Wi-Fi dual (Punto de Acceso + Cliente):
 *      * Siempre crea su propia red Wi-Fi: "ControlAula" / clave "12345678"
 *        Acceso directo en http://192.168.4.1 o http://controlaula.local
 *      * Ademas intenta conectarse a las redes Wi-Fi de respaldo en config.h
 *        para sincronizar fecha y hora por NTP si hay salida a Internet.
 *  - Pines fisicos de hardware:
 *      * Rele de iluminacion: GPIO 26 (activo en ALTO)
 *      * Emisor infrarrojo (BC337 + LEDs IR): GPIO 18
 *      * Receptor infrarrojo KY-022: GPIO 15
 *      * LED indicador de estado: GPIO 2
 * =============================================================================
 */

#include "config.h"
#include "storage_db.h"
#include "web_assets.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <WebServer.h>
#include <WiFi.h>

// -----------------------------------------------------------------------------
// INSTANCIAS DE SERVICIOS DE RED Y PERIFERICOS INFRARROJOS
// -----------------------------------------------------------------------------
WebServer servidorLocal(PUERTO_LOCAL_HTTP);
DNSServer dnsPortal;
IRsend emisorIR(PIN_EMISOR_IR);
IRrecv receptorIR(PIN_RECEPTOR_IR, 1024, 15, true);
decode_results resultadosIR;

// -----------------------------------------------------------------------------
// LISTA DE REDES WI-FI CLIENTE (STA) DE RESPALDO
// -----------------------------------------------------------------------------
struct ConfigRedWifi {
  const char *nombre;
  const char *clave;
};

const ConfigRedWifi REDES_WIFI[] = {
    {WIFI_RED_1, WIFI_CLAVE_1},
#ifdef WIFI_RED_2
    {WIFI_RED_2, WIFI_CLAVE_2},
#endif
#ifdef WIFI_RED_3
    {WIFI_RED_3, WIFI_CLAVE_3},
#endif
#ifdef WIFI_RED_4
    {WIFI_RED_4, WIFI_CLAVE_4},
#endif
#ifdef WIFI_RED_5
    {WIFI_RED_5, WIFI_CLAVE_5},
#endif
#ifdef WIFI_RED_6
    {WIFI_RED_6, WIFI_CLAVE_6},
#endif
};
const int TOTAL_REDES_WIFI = sizeof(REDES_WIFI) / sizeof(REDES_WIFI[0]);

// -----------------------------------------------------------------------------
// VARIABLES DE ESTADO EN TIEMPO REAL
// -----------------------------------------------------------------------------
int estadoLucesReal = 0;
unsigned long ultimoCambioLedMs = 0;
bool estadoLed = false;
unsigned long ultimaReconexionClienteMs = 0;
int indiceRedActual = 0;
bool mdnsIniciado = false;
bool ntpIniciado = false;

// Temporizador no bloqueante para el segundo pulso de apagado del proyector
// Epson
bool segundoPulsoEpsonPendiente = false;
unsigned long momentoSegundoPulsoEpsonMs = 0;

// Control de frecuencia para la verificacion de horarios automaticos
unsigned long ultimaRevisionHorariosMs = 0;

// -----------------------------------------------------------------------------
// DECLARACIONES PREVIAS DE FUNCIONES
// -----------------------------------------------------------------------------
void configurarServidorWeb();
void vigilarWifiCliente();
void actualizarLedEstado();
void verificarHorariosAutomaticos();
void verificarCapturaIr();
void verificarComandosSerie();
void verificarSegundoPulsoEpson();
void emitirRafagaDiagnostico();
void probarBucleIr();
void aplicarHardwareLuces(int aulaId, int nuevoEstado);
void emitirIrDispositivo(int aulaId, const String &dispositivo,
                         const String &accion);
int apagarTodoEnAulaLocal(int aulaId, const String &origen,
                          const String &actor);
int apagarServicioGlobalLocal(const String &servicio, const String &origen,
                              const String &actor, const String &motivo = "");

// Pausa y reanuda el receptor infrarrojo para evitar conflictos durante
// escrituras en Flash
void pausarIrAntesDeFlash() { receptorIR.disableIRIn(); }
void reanudarIrDespuesDeFlash() { receptorIR.enableIRIn(); }

// -----------------------------------------------------------------------------
// UTILIDADES HTTP, COOKIES, JSON Y VALIDACION DE SESION
// -----------------------------------------------------------------------------

// Envia un recurso estatico comprimido en GZIP desde la memoria Flash (PROGMEM)
void enviarRecursoGz(const uint8_t *datos, size_t longitud,
                     const char *tipoMime, bool cacheable = true) {
  servidorLocal.sendHeader("Content-Encoding", "gzip");
  if (cacheable) {
    servidorLocal.sendHeader("Cache-Control", "public, max-age=86400");
  } else {
    servidorLocal.sendHeader("Cache-Control",
                             "no-store, no-cache, must-revalidate");
  }
  servidorLocal.send_P(200, tipoMime, (const char *)datos, longitud);
}

// Envia un archivo binario sin compresion adicional (iconos PNG y archivo APK)
void enviarRecursoCrudo(const uint8_t *datos, size_t longitud,
                        const char *tipoMime) {
  servidorLocal.sendHeader("Cache-Control", "public, max-age=86400");
  servidorLocal.send_P(200, tipoMime, (const char *)datos, longitud);
}

// Envia una respuesta JSON con cabeceras sin cache y soporte CORS local
void responderJson(int codigoHttp, const String &json) {
  servidorLocal.sendHeader("Cache-Control", "no-store");
  servidorLocal.sendHeader("Access-Control-Allow-Origin", "*");
  servidorLocal.sendHeader("Access-Control-Allow-Methods",
                           "GET, POST, OPTIONS");
  servidorLocal.sendHeader("Access-Control-Allow-Headers",
                           "Content-Type, X-CSRF-Token, Authorization");
  servidorLocal.send(codigoHttp, "application/json; charset=utf-8", json);
}

// Construye y envia una respuesta de error JSON estandarizada
void responderErrorJson(int codigoHttp, const String &mensaje) {
  CA_DOC_JSON(doc, 256);
  doc["ok"] = false;
  doc["error"] = mensaje;
  String salida;
  serializeJson(doc, salida);
  responderJson(codigoHttp, salida);
}

// Construye y envia una respuesta de exito JSON con mensaje informativo
void responderExitoMensaje(const String &mensaje) {
  CA_DOC_JSON(doc, 384);
  doc["ok"] = true;
  doc["mensaje"] = mensaje;
  String salida;
  serializeJson(doc, salida);
  responderJson(200, salida);
}

// Realiza una redireccion HTTP temporal (codigo 302)
void redirigirA(const String &destino) {
  servidorLocal.sendHeader("Location", destino, true);
  servidorLocal.sendHeader("Cache-Control", "no-store");
  servidorLocal.send(302, "text/plain", "");
}

// Extrae el valor de una cookie especifica desde la cabecera HTTP Cookie
String obtenerCookie(const String &nombre) {
  if (!servidorLocal.hasHeader("Cookie"))
    return "";
  String cookies = servidorLocal.header("Cookie");
  String buscado = nombre + "=";
  int inicio = 0;
  while (inicio < (int)cookies.length()) {
    int puntoComa = cookies.indexOf(';', inicio);
    if (puntoComa < 0)
      puntoComa = cookies.length();
    String par = cookies.substring(inicio, puntoComa);
    par.trim();
    if (par.startsWith(buscado)) {
      return par.substring(buscado.length());
    }
    inicio = puntoComa + 1;
  }
  return "";
}

// Devuelve la IP del cliente Wi-Fi si esta conectado, o la IP del AP propio
String obtenerIpActiva() {
  if (WiFi.status() == WL_CONNECTED) {
    return WiFi.localIP().toString();
  }
  return WiFi.softAPIP().toString();
}

// Devuelve la intensidad de senal Wi-Fi (RSSI en dBm)
int obtenerSenalWifiActiva() {
  if (WiFi.status() == WL_CONNECTED) {
    return WiFi.RSSI();
  }
  return -35; // Senal local directa del Punto de Acceso del ESP32
}

// Obtiene el usuario autenticado verificando la cookie de sesion CA_SID
int obtenerUsuarioDeSesion(RegistroSesion *&sesionSalida) {
  sesionSalida = nullptr;
  String idSesion = obtenerCookie("CA_SID");
  if (idSesion.length() == 0)
    return -1;
  RegistroSesion *ses = buscarSesionPorId(idSesion);
  if (!ses)
    return -1;
  int indiceUsr = buscarIndiceUsuario(ses->usuarioId);
  if (indiceUsr < 0 || !bdUsuarios[indiceUsr].activo) {
    destruirSesion(idSesion);
    return -1;
  }
  sesionSalida = ses;
  return indiceUsr;
}

// Exige sesion valida (y opcionalmente rol administrador) para las rutas /api/
bool requerirAutenticacionApi(RegistroSesion *&sesionSalida,
                              int &indiceUsrSalida, bool soloAdmin = false) {
  indiceUsrSalida = obtenerUsuarioDeSesion(sesionSalida);
  if (indiceUsrSalida < 0) {
    responderErrorJson(401, "Acceso no autorizado");
    return false;
  }
  if (soloAdmin && bdUsuarios[indiceUsrSalida].rol != "admin") {
    responderErrorJson(
        403,
        "Acceso denegado: esta operacion requiere permisos de administrador");
    return false;
  }
  return true;
}

// Valida el token anti-CSRF enviado en la cabecera o en el cuerpo de la
// peticion
bool validarTokenCsrf(RegistroSesion *sesion, JsonObjectConst cuerpoObj) {
  if (!sesion)
    return false;
  String token = servidorLocal.header("X-CSRF-Token");
  token.trim();
  if (token.length() == 0 && !cuerpoObj.isNull()) {
    token = cuerpoObj["csrf_token"] | "";
    token.trim();
  }
  if (token.length() == 0 && servidorLocal.hasArg("csrf_token")) {
    token = servidorLocal.arg("csrf_token");
    token.trim();
  }
  if (token != sesion->tokenCsrf) {
    responderErrorJson(403, "Token CSRF invalido o expirado");
    return false;
  }
  return true;
}

// Determina que aula puede operar el usuario segun su rol (admin o cuenta fija
// de aula)
int resolverAulaIdPermitida(int indiceUsr, int aulaIdSolicitada) {
  RegistroUsuario &usr = bdUsuarios[indiceUsr];
  if (usr.rol != "admin") {
    return (usr.aulaId > 0) ? usr.aulaId : ID_AULA_LOCAL;
  }
  if (aulaIdSolicitada > 0 && buscarIndiceAula(aulaIdSolicitada) >= 0) {
    return aulaIdSolicitada;
  }
  return (bdTotalAulas > 0) ? bdAulas[0].id : ID_AULA_LOCAL;
}

// Deserializa el cuerpo JSON recibido en una peticion POST
bool analizarCuerpoJson(JsonDocument &doc) {
  String textoCrudo = servidorLocal.arg("plain");
  textoCrudo.trim();
  if (textoCrudo.length() == 0)
    return true;
  DeserializationError error = deserializeJson(doc, textoCrudo);
  return !error;
}

// -----------------------------------------------------------------------------
// CONTROL REAL DE HARDWARE (RELE EN GPIO 26 + EMISOR IR EN GPIO 18)
// -----------------------------------------------------------------------------

// Activa o desactiva el rele de iluminacion del aula conectada a este ESP32
void aplicarHardwareLuces(int aulaId, int nuevoEstado) {
  if (aulaId != ID_AULA_LOCAL)
    return;
  estadoLucesReal = (nuevoEstado == 1) ? 1 : 0;
  digitalWrite(PIN_RELE_LUCES, estadoLucesReal == 1 ? HIGH : LOW);
  Serial.printf("[RELE GPIO %d] Luces -> %s\n", PIN_RELE_LUCES,
                estadoLucesReal == 1 ? "ENCENDIDAS (ALTO)" : "APAGADAS (BAJO)");
}

// Envia una trama infrarroja NEC de 32 bits compatible con proyectores Epson
void enviarTramaEpsonNec(uint32_t codigo) {
  receptorIR.disableIRIn();
  delay(10);
  if ((codigo & 0xFFFF0000UL) == 0xC1AA0000UL) {
    emisorIR.sendNEC(CODIGO_PROYECTOR_PREAMBULO_DEF, 32);
    delay(28);
  }
  emisorIR.sendNEC(codigo, 32);
  delay(15);
  receptorIR.enableIRIn();
}

// Emite la senal infrarroja correspondiente para el aire acondicionado o
// proyector
void emitirIrDispositivo(int aulaId, const String &dispositivo,
                         const String &accion) {
  // Solo se emite senal infrarroja fisica si el comando corresponde al aula de
  // esta placa
  if (aulaId != ID_AULA_LOCAL)
    return;

  String disp = aMinusculasRecortado(dispositivo);
  String acc = aMinusculasRecortado(accion);

  if (disp == "aire") {
    uint32_t codigo =
        (acc == "apagar") ? CODIGO_AIRE_APAGAR_DEF : CODIGO_AIRE_PRENDER_DEF;
    Serial.printf("[IR GPIO %d] Aire BGH/Star COOLIX %s -> 0x%06lX\n",
                  PIN_EMISOR_IR, acc.c_str(), (unsigned long)codigo);
    receptorIR.disableIRIn();
    delay(10);
    emisorIR.sendCOOLIX(codigo, 24, 2);
    delay(15);
    receptorIR.enableIRIn();
    return;
  }

  if (disp == "proyector") {
    uint32_t codigo = 0;
    uint32_t codigoAlternativo = 0;
    bool esApagar = false;

    if (acc == "prender" || acc == "encender") {
      codigo = CODIGO_PROYECTOR_PRENDER_DEF;
    } else if (acc == "apagar") {
      codigo = CODIGO_PROYECTOR_APAGAR_DEF;
      esApagar = true;
    } else if (acc == "hdmi1") {
      codigo = CODIGO_PROYECTOR_HDMI1_DEF;
    } else if (acc == "hdmi2") {
      codigo = CODIGO_PROYECTOR_HDMI2_DEF;
    } else if (acc == "vga") {
      codigo = CODIGO_PROYECTOR_VGA_DEF;
    } else if (acc == "freeze") {
      codigo = CODIGO_PROYECTOR_CONGELAR_DEF;
    } else if (acc == "av_mute" || acc == "vol_mute" || acc == "mute") {
      codigo = CODIGO_PROYECTOR_SILENCIO_DEF;
    } else if (acc == "vol_mas" || acc == "subir") {
      codigo = CODIGO_PROYECTOR_VOL_MAS_DEF;
      codigoAlternativo = CODIGO_PROYECTOR_VOL_MAS_ALT;
    } else if (acc == "vol_menos" || acc == "bajar") {
      codigo = CODIGO_PROYECTOR_VOL_MENOS_DEF;
      codigoAlternativo = CODIGO_PROYECTOR_VOL_MENOS_ALT;
    } else if (acc == "enter") {
      codigo = CODIGO_PROYECTOR_ACEPTAR_DEF;
    }

    if (codigo != 0) {
      Serial.printf("[IR GPIO %d] Proyector Epson NEC %s -> 0x%08lX\n",
                    PIN_EMISOR_IR, acc.c_str(), (unsigned long)codigo);
      enviarTramaEpsonNec(codigo);
      if (codigoAlternativo != 0) {
        delay(55);
        enviarTramaEpsonNec(codigoAlternativo);
      }
      if (esApagar) {
        // Los proyectores Epson piden confirmar apagado con un 2do pulso tras 2
        // segundos
        segundoPulsoEpsonPendiente = true;
        momentoSegundoPulsoEpsonMs = millis() + PAUSA_PROYECTOR_APAGAR_MS;
        Serial.println(
            F("[IR EPSON] Segundo pulso de apagado programado en 2000 ms"));
      }
    }
  }
}

// Dispara el segundo pulso de apagado Epson cuando transcurren los 2000 ms sin
// bloquear HTTP
void verificarSegundoPulsoEpson() {
  if (!segundoPulsoEpsonPendiente)
    return;
  if ((long)(millis() - momentoSegundoPulsoEpsonMs) >= 0) {
    segundoPulsoEpsonPendiente = false;
    Serial.println(
        F("[IR EPSON] Enviando segundo pulso de confirmacion de apagado..."));
    enviarTramaEpsonNec(CODIGO_PROYECTOR_APAGAR_DEF);
  }
}

// Apaga luces, aire y proyector en un aula especifica
int apagarTodoEnAulaLocal(int aulaId, const String &origen,
                          const String &actor) {
  int indice = buscarIndiceAula(aulaId);
  if (indice < 0)
    return 0;
  RegistroAula &aula = bdAulas[indice];
  aula.luces = 0;
  aula.aireEncendido = 0;
  aula.proyEncendido = 0;
  aula.proyCongelado = 0;
  aula.proySilencio = 0;

  aplicarHardwareLuces(aulaId, 0);
  emitirIrDispositivo(aulaId, "aire", "apagar");
  delay(80);
  emitirIrDispositivo(aulaId, "proyector", "apagar");

  registrarEventoLocal(origen, "APAGAR_TODO_AULA",
                       "Apagado total en '" + aula.nombre + "' por " + actor,
                       aulaId);
  return 2;
}

// Apaga un servicio especifico (o todo) en todas las aulas activas del sistema
int apagarServicioGlobalLocal(const String &servicio, const String &origen,
                              const String &actor, const String &motivo) {
  int afectadas = 0;
  for (int i = 0; i < bdTotalAulas; i++) {
    RegistroAula &aula = bdAulas[i];
    if (!aula.activa)
      continue;
    afectadas++;
    if (servicio == "luces" || servicio == "todo") {
      aula.luces = 0;
      aplicarHardwareLuces(aula.id, 0);
    }
    if (servicio == "aire" || servicio == "todo") {
      aula.aireEncendido = 0;
      emitirIrDispositivo(aula.id, "aire", "apagar");
    }
    if (servicio == "proyector" || servicio == "todo") {
      aula.proyEncendido = 0;
      aula.proyCongelado = 0;
      aula.proySilencio = 0;
      emitirIrDispositivo(aula.id, "proyector", "apagar");
    }
  }
  String detalle = motivo.length() > 0
                       ? (motivo + " (servicio: " + servicio + ", " +
                          String(afectadas) + " espacios)")
                       : ("Apagado global (" + servicio + ") en " +
                          String(afectadas) + " espacios por " + actor);
  registrarEventoLocal(origen, "APAGADO_GLOBAL", detalle, 0);
  return afectadas;
}

// -----------------------------------------------------------------------------
// CONFIGURACION INICIAL AL ENCENDER EL ESP32 (setup)
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println(
      F("============================================================"));
  Serial.println(F("  CONTROL DE AULA - MODO 100% AUTONOMO EN ESP32"));
  Serial.print(F("  Version de firmware: "));
  Serial.println(F(VERSION_FIRMWARE));
  Serial.println(
      F("============================================================"));

  // 1. Inicializar salidas fisicas: rele de luces (apagado al arrancar) y LED
  // de estado
  pinMode(PIN_RELE_LUCES, OUTPUT);
  digitalWrite(PIN_RELE_LUCES, LOW);
  estadoLucesReal = 0;

  pinMode(PIN_LED_ESTADO, OUTPUT);
  digitalWrite(PIN_LED_ESTADO, LOW);

  // 2. Inicializar emisor y receptor infrarrojo
  emisorIR.begin();
  receptorIR.setUnknownThreshold(30);
  receptorIR.enableIRIn();

  // 3. Montar base de datos local en LittleFS y registrar proteccion IR
  cbAntesDeEscribirFlash = pausarIrAntesDeFlash;
  cbDespuesDeEscribirFlash = reanudarIrDespuesDeFlash;
  configurarZonaHorariaAR();
  iniciarBaseDeDatos();

  // 4. Iniciar Wi-Fi en modo dual: Punto de Acceso propio siempre encendido +
  // cliente STA
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(RED_AP_NOMBRE, RED_AP_CLAVE);
  delay(150);
  IPAddress ipAp = WiFi.softAPIP();

  // Servidor DNS en puerto 53 para portal cautivo en el Punto de Acceso propio
  dnsPortal.start(53, "*", ipAp);

  Serial.println(
      F("------------------------------------------------------------"));
  Serial.print(F("[RED PROPIA AP] Nombre Wi-Fi: "));
  Serial.print(F(RED_AP_NOMBRE));
  Serial.print(F(" | Clave: "));
  Serial.println(F(RED_AP_CLAVE));
  Serial.print(F("[RED PROPIA AP] Abrir en navegador: http://"));
  Serial.println(ipAp);
  Serial.println(
      F("------------------------------------------------------------"));

  // Intento rapido de conexion a las redes Wi-Fi de respaldo configuradas en
  // config.h
  for (int i = 0; i < TOTAL_REDES_WIFI; i++) {
    if (strlen(REDES_WIFI[i].nombre) == 0)
      continue;
    indiceRedActual = i;
    Serial.print(F("[WIFI CLIENTE] Probando red ("));
    Serial.print(i + 1);
    Serial.print(F("/"));
    Serial.print(TOTAL_REDES_WIFI);
    Serial.print(F("): "));
    Serial.println(REDES_WIFI[i].nombre);

    WiFi.disconnect(false);
    delay(50);
    WiFi.begin(REDES_WIFI[i].nombre, REDES_WIFI[i].clave);
    unsigned long inicioEspera = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - inicioEspera < 3000)) {
      digitalWrite(PIN_LED_ESTADO, !digitalRead(PIN_LED_ESTADO));
      delay(180);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED)
      break;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("[WIFI CLIENTE] Conectado a "));
    Serial.print(WiFi.SSID());
    Serial.print(F(" | IP: http://"));
    Serial.println(WiFi.localIP());
    configTime(DESFASE_GMT_SEG, DESFASE_VERANO_SEG, "pool.ntp.org",
               "time.nist.gov");
    ntpIniciado = true;
  } else {
    WiFi.disconnect(false);
    Serial.println(F("[WIFI CLIENTE] Sin red externa por ahora (la red propia "
                     "ControlAula ya funciona)."));
  }

  // 5. Iniciar servicio mDNS para acceder por http://controlaula.local
  if (MDNS.begin(NOMBRE_MDNS)) {
    MDNS.addService("http", "tcp", PUERTO_LOCAL_HTTP);
    mdnsIniciado = true;
    Serial.print(F("[mDNS] Disponible tambien en: http://"));
    Serial.print(F(NOMBRE_MDNS));
    Serial.println(F(".local"));
  }

  // 6. Configurar cabeceras a leer y arrancar el servidor web HTTP en puerto 80
  const char *cabecerasSeguidas[] = {"Cookie", "X-CSRF-Token", "Authorization"};
  servidorLocal.collectHeaders(cabecerasSeguidas, 3);
  configurarServidorWeb();
  servidorLocal.begin();

  Serial.print(F("[MEMORIA] RAM libre: "));
  Serial.print(ESP.getFreeHeap());
  Serial.println(F(" bytes"));
  Serial.println(F("[SISTEMA] Servidor web ESP32 listo en puerto 80."));
  Serial.println(
      F("  Usuarios iniciales -> admin / admin123 | aula101 / aula123"));
  Serial.println(F("  Comandos por serie -> ip | probar | rafaga | resetdb"));
}

// -----------------------------------------------------------------------------
// BUCLE PRINCIPAL DE EJECUCION CONTINUA (NO BLOQUEANTE)
// -----------------------------------------------------------------------------
void loop() {
  dnsPortal.processNextRequest();
  servidorLocal.handleClient();
  verificarSegundoPulsoEpson();
  verificarCapturaIr();
  verificarComandosSerie();
  verificarHorariosAutomaticos();
  vigilarWifiCliente();
  actualizarLedEstado();
}

// -----------------------------------------------------------------------------
// TAREAS PERIODICAS EN SEGUNDO PLANO
// -----------------------------------------------------------------------------

// Reintenta conectar a una red Wi-Fi externa sin cortar el Punto de Acceso
// propio
void vigilarWifiCliente() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!ntpIniciado) {
      configTime(DESFASE_GMT_SEG, DESFASE_VERANO_SEG, "pool.ntp.org",
                 "time.nist.gov");
      ntpIniciado = true;
    }
    return;
  }
  unsigned long ahora = millis();
  if (ahora - ultimaReconexionClienteMs >= 25000) {
    ultimaReconexionClienteMs = ahora;
    if (WiFi.softAPgetStationNum() == 0) {
      WiFi.disconnect(false);
      delay(50);
      indiceRedActual = (indiceRedActual + 1) % TOTAL_REDES_WIFI;
      WiFi.begin(REDES_WIFI[indiceRedActual].nombre,
                 REDES_WIFI[indiceRedActual].clave);
    }
  }
}

// Mantiene el LED azul encendido fijo si hay conexion o parpadeando si espera
// clientes
void actualizarLedEstado() {
  if (WiFi.status() == WL_CONNECTED || WiFi.softAPgetStationNum() > 0) {
    digitalWrite(PIN_LED_ESTADO, HIGH);
  } else {
    unsigned long ahora = millis();
    if (ahora - ultimoCambioLedMs >= 900) {
      ultimoCambioLedMs = ahora;
      estadoLed = !estadoLed;
      digitalWrite(PIN_LED_ESTADO, estadoLed ? HIGH : LOW);
    }
  }
}

// Revisa cada 15 segundos si corresponde disparar algun horario de cierre
// automatico
void verificarHorariosAutomaticos() {
  unsigned long ahora = millis();
  if (ahora - ultimaRevisionHorariosMs < 15000)
    return;
  ultimaRevisionHorariosMs = ahora;

  if (bdTotalHorarios == 0)
    return;
  struct tm horaActualTm;
  if (!obtenerHoraLocalStruct(horaActualTm))
    return;

  String horaActual = obtenerHoraHHMM();
  String fechaHoy = obtenerFechaYYYYMMDD();
  String diaTexto = String(obtenerDiaSemanaISO());

  bool huboCambio = false;
  for (int i = 0; i < bdTotalHorarios; i++) {
    RegistroHorario &hor = bdHorarios[i];
    if (!hor.activo)
      continue;
    if (hor.hora != horaActual)
      continue;
    if (hor.ultimaEjecucion == fechaHoy)
      continue;
    if (hor.dias.indexOf(diaTexto) < 0)
      continue;

    hor.ultimaEjecucion = fechaHoy;
    huboCambio = true;
    Serial.printf("[HORARIO AUTO] Ejecutando '%s' (%s -> %s)\n",
                  hor.nombre.c_str(), hor.hora.c_str(), hor.accion.c_str());
    apagarServicioGlobalLocal(hor.accion, "horario", "sistema",
                              "Cierre automático '" + hor.nombre + "'");
  }
  if (huboCambio) {
    guardarBaseDeDatos();
  }
}

// -----------------------------------------------------------------------------
// RECEPTOR INFRARROJO KY-022 (LECTURA DE CONTROLES REMOTOS FISICOS)
// -----------------------------------------------------------------------------
void verificarCapturaIr() {
  if (!receptorIR.decode(&resultadosIR))
    return;

  uint16_t longitudCruda = getCorrectedRawLength(&resultadosIR);
  if (resultadosIR.decode_type == UNKNOWN && longitudCruda < 30) {
    receptorIR.resume();
    return;
  }

  String protocolo = typeToString(resultadosIR.decode_type);
  String valorHex = resultToHexidecimal(&resultadosIR);
  int bits = resultadosIR.bits;

  // Descartar ruido o preambulo Epson repetido
  if (valorHex.equalsIgnoreCase("0x81C00FF0") && longitudCruda < 130) {
    receptorIR.resume();
    return;
  }

  receptorIR.resume();

  if (valorHex.equalsIgnoreCase("0x81C00FF0"))
    return;

  Serial.printf("[KY-022] Capturado -> Protocolo: %s | HEX: %s | Bits: %d\n",
                protocolo.c_str(), valorHex.c_str(), bits);
  registrarCapturaIRLocal(protocolo, valorHex, bits);
}

// -----------------------------------------------------------------------------
// HERRAMIENTAS DE DIAGNOSTICO POR MONITOR SERIE USB
// -----------------------------------------------------------------------------
void emitirRafagaDiagnostico() {
  Serial.println(
      F("[DIAGNOSTICO IR] Emitiendo rafaga de 3 segundos en GPIO 18..."));
  receptorIR.disableIRIn();
  unsigned long inicio = millis();
  while (millis() - inicio < 3000) {
    emisorIR.sendNEC(CODIGO_AIRE_PRENDER_DEF, 32);
    delay(80);
    servidorLocal.handleClient();
  }
  receptorIR.enableIRIn();
  Serial.println(F("[DIAGNOSTICO IR] Rafaga completada."));
}

void probarBucleIr() {
  Serial.println(
      F("\n[AUTOPRUEBA IR] Emisor GPIO 18 -> Receptor KY-022 GPIO 15..."));
  receptorIR.enableIRIn();
  receptorIR.resume();
  delay(80);
  bool exito = false;
  String codigoCapturado = "";
  for (int i = 1; i <= 3; i++) {
    emisorIR.sendNEC(CODIGO_PROYECTOR_PRENDER_DEF, 32);
    delay(120);
    if (receptorIR.decode(&resultadosIR)) {
      exito = true;
      codigoCapturado = resultToHexidecimal(&resultadosIR);
      receptorIR.resume();
      break;
    }
  }
  if (exito) {
    Serial.print(F(">>> EXITO: Emisor y receptor IR funcionando. Capturado: "));
    Serial.println(codigoCapturado);
  } else {
    Serial.println(F(">>> Sin senal en KY-022. Revisar transistor BC337 (base "
                     "con 330 ohm a GPIO 18)."));
  }
}

void verificarComandosSerie() {
  if (!Serial.available())
    return;
  String comando = Serial.readStringUntil('\n');
  comando.trim();
  if (comando.equalsIgnoreCase("test") || comando.equalsIgnoreCase("probar") ||
      comando.equalsIgnoreCase("bucle")) {
    probarBucleIr();
  } else if (comando.equalsIgnoreCase("rafaga") ||
             comando.equalsIgnoreCase("test_ir")) {
    emitirRafagaDiagnostico();
  } else if (comando.equalsIgnoreCase("ip") ||
             comando.equalsIgnoreCase("info")) {
    Serial.println(F("\n--- ESTADO DEL ESP32 AUTONOMO ---"));
    Serial.print(F("Red AP Wi-Fi: "));
    Serial.print(F(RED_AP_NOMBRE));
    Serial.print(F(" | IP AP: http://"));
    Serial.println(WiFi.softAPIP());
    Serial.print(F("Clientes en AP: "));
    Serial.println(WiFi.softAPgetStationNum());
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print(F("Wi-Fi Cliente: "));
      Serial.print(WiFi.SSID());
      Serial.print(F(" | IP Cliente: http://"));
      Serial.println(WiFi.localIP());
    } else {
      Serial.println(F("Wi-Fi Cliente: No conectado"));
    }
    Serial.print(F("Direccion mDNS: http://"));
    Serial.print(F(NOMBRE_MDNS));
    Serial.println(F(".local"));
    Serial.print(F("Hora local: "));
    Serial.println(obtenerFechaHoraISO());
    Serial.print(F("RAM libre: "));
    Serial.print(ESP.getFreeHeap());
    Serial.println(F(" bytes\n"));
  } else if (comando.equalsIgnoreCase("resetdb")) {
    Serial.println(F("[BD] Restaurando base de datos de fabrica..."));
    cargarDatosPorDefecto();
    guardarBaseDeDatos();
    Serial.println(
        F("[BD] Base restaurada (admin/admin123, aula101/aula123)."));
  }
}

// -----------------------------------------------------------------------------
// DEFINICION DE TODAS LAS RUTAS WEB Y API REST DEL ESP32
// -----------------------------------------------------------------------------
void configurarServidorWeb() {
  // =========================================================================
  // 1. PAGINAS HTML Y RECURSOS ESTATICOS (GZIP EN FLASH PROGMEM)
  // =========================================================================
  auto servirPanelPrincipal = []() {
    RegistroSesion *ses = nullptr;
    if (obtenerUsuarioDeSesion(ses) < 0) {
      redirigirA("/login.php");
      return;
    }
    enviarRecursoGz(RECURSO_INDEX_HTML_GZ, RECURSO_INDEX_HTML_GZ_TAM,
                    "text/html; charset=utf-8", false);
  };
  servidorLocal.on("/", HTTP_GET, servirPanelPrincipal);
  servidorLocal.on("/index.php", HTTP_GET, servirPanelPrincipal);
  servidorLocal.on("/index.html", HTTP_GET, servirPanelPrincipal);

  // Pantalla de inicio de sesion
  servidorLocal.on("/login.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    if (obtenerUsuarioDeSesion(ses) >= 0) {
      redirigirA("/index.php");
      return;
    }
    enviarRecursoGz(RECURSO_LOGIN_HTML_GZ, RECURSO_LOGIN_HTML_GZ_TAM,
                    "text/html; charset=utf-8", false);
  });

  // Procesamiento del inicio de sesion (acepta JSON o formulario HTML)
  servidorLocal.on("/login.php", HTTP_POST, []() {
    String usuario = "";
    String clave = "";
    long marcaTiempoCliente = 0;
    bool esJson = false;

    String textoCrudo = servidorLocal.arg("plain");
    textoCrudo.trim();
    if (textoCrudo.startsWith("{")) {
      esJson = true;
      CA_DOC_JSON(doc, 512);
      if (!deserializeJson(doc, textoCrudo)) {
        usuario = doc["usuario"] | "";
        clave = doc["password"] | "";
        marcaTiempoCliente = doc["client_ts"] | 0L;
      }
    } else {
      usuario = servidorLocal.arg("usuario");
      clave = servidorLocal.arg("password");
    }

    if (marcaTiempoCliente > 1700000000L)
      sincronizarHoraDesdeUnix(marcaTiempoCliente);

    String mensajeError = "";
    int indiceUsr = autenticarUsuarioLocal(usuario, clave, mensajeError);
    if (indiceUsr >= 0) {
      RegistroUsuario &usr = bdUsuarios[indiceUsr];
      RegistroSesion *ses = crearSesion(usr.id);
      registrarEventoLocal("panel", "INICIO_SESION",
                           "Inicio de sesion exitoso de '" + usr.usuario +
                               "' (rol: " + usr.rol + ")",
                           usr.aulaId);

      servidorLocal.sendHeader("Set-Cookie",
                               "CA_SID=" + ses->idSesion +
                                   "; Path=/; HttpOnly; SameSite=Lax");
      if (esJson) {
        CA_DOC_JSON(res, 256);
        res["ok"] = true;
        res["usuario"] = usr.usuario;
        res["rol"] = usr.rol;
        String salida;
        serializeJson(res, salida);
        responderJson(200, salida);
      } else {
        redirigirA("/index.php");
      }
    } else {
      registrarEventoLocal(
          "seguridad", "FALLO_LOGIN",
          "Intento fallido de acceso con usuario '" + usuario + "'", 0);
      if (esJson) {
        responderErrorJson(401, mensajeError);
      } else {
        redirigirA("/login.php?err=Credenciales+incorrectas");
      }
    }
  });

  // Cierre de sesion
  servidorLocal.on("/logout.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = obtenerUsuarioDeSesion(ses);
    if (indiceUsr >= 0) {
      registrarEventoLocal("panel", "CIERRE_SESION",
                           "Cierre de sesion de '" +
                               bdUsuarios[indiceUsr].usuario + "'",
                           bdUsuarios[indiceUsr].aulaId);
      destruirSesion(ses->idSesion);
    }
    servidorLocal.sendHeader(
        "Set-Cookie", "CA_SID=; Path=/; Max-Age=0; HttpOnly; SameSite=Lax");
    redirigirA("/login.php");
  });

  // Recursos estaticos web, PWA y aplicacion Android .apk
  servidorLocal.on("/assets/css/estilos.css", HTTP_GET, []() {
    enviarRecursoGz(RECURSO_ESTILOS_CSS_GZ, RECURSO_ESTILOS_CSS_GZ_TAM,
                    "text/css; charset=utf-8", true);
  });

  servidorLocal.on("/assets/js/panel.js", HTTP_GET, []() {
    enviarRecursoGz(RECURSO_PANEL_JS_GZ, RECURSO_PANEL_JS_GZ_TAM,
                    "application/javascript; charset=utf-8", true);
  });

  servidorLocal.on("/assets/icons/icon.svg", HTTP_GET, []() {
    enviarRecursoGz(RECURSO_ICONO_SVG_GZ, RECURSO_ICONO_SVG_GZ_TAM,
                    "image/svg+xml", true);
  });

  servidorLocal.on("/assets/icons/icon-192.png", HTTP_GET, []() {
    enviarRecursoCrudo(RECURSO_ICONO_192_PNG, RECURSO_ICONO_192_PNG_TAM,
                       "image/png");
  });

  servidorLocal.on("/assets/icons/apple-touch-icon.png", HTTP_GET, []() {
    enviarRecursoCrudo(RECURSO_ICONO_192_PNG, RECURSO_ICONO_192_PNG_TAM,
                       "image/png");
  });

  servidorLocal.on("/assets/icons/icon-512.png", HTTP_GET, []() {
    enviarRecursoCrudo(RECURSO_ICONO_512_PNG, RECURSO_ICONO_512_PNG_TAM,
                       "image/png");
  });

  servidorLocal.on("/manifest.json", HTTP_GET, []() {
    enviarRecursoGz(RECURSO_MANIFIESTO_JSON_GZ, RECURSO_MANIFIESTO_JSON_GZ_TAM,
                    "application/manifest+json; charset=utf-8", true);
  });

  servidorLocal.on("/sw.js", HTTP_GET, []() {
    servidorLocal.sendHeader("Service-Worker-Allowed", "/");
    enviarRecursoGz(RECURSO_SW_JS_GZ, RECURSO_SW_JS_GZ_TAM,
                    "application/javascript; charset=utf-8", false);
  });

  servidorLocal.on("/ControlAula.apk", HTTP_GET, []() {
    servidorLocal.sendHeader("Content-Disposition",
                             "attachment; filename=\"ControlAula.apk\"");
    enviarRecursoCrudo(RECURSO_APP_APK, RECURSO_APP_APK_TAM,
                       "application/vnd.android.package-archive");
  });

  // =========================================================================
  // 2. API SESION ACTIVA Y SINCRONIZACION DE HORA (GET /api/sesion.php)
  // =========================================================================
  servidorLocal.on("/api/sesion.php", HTTP_GET, []() {
    if (servidorLocal.hasArg("client_ts")) {
      sincronizarHoraDesdeUnix(servidorLocal.arg("client_ts").toInt());
    }
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    RegistroUsuario &usr = bdUsuarios[indiceUsr];
    int aulaId = (usr.aulaId > 0) ? usr.aulaId : ID_AULA_LOCAL;
    int indiceAula = buscarIndiceAula(aulaId);

    CA_DOC_JSON(doc, 1536);
    doc["ok"] = true;
    doc["usuario_id"] = usr.id;
    doc["usuario"] = usr.usuario;
    doc["nombre_completo"] = usr.nombreCompleto;
    doc["rol"] = usr.rol;
    doc["aula_id"] = aulaId;
    doc["aula_nombre"] =
        (indiceAula >= 0) ? bdAulas[indiceAula].nombre : "Aula 101";
    doc["aula_tipo"] = (indiceAula >= 0) ? bdAulas[indiceAula].tipo : "Aula";
    doc["csrf_token"] = ses->tokenCsrf;
    if (usr.preferenciasJson.length() > 2) {
      CA_DOC_JSON(docPrefs, 768);
      if (!deserializeJson(docPrefs, usr.preferenciasJson)) {
        doc["preferencias"].set(docPrefs.as<JsonVariantConst>());
      }
    }

    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 3. API ESTADO ACTUAL DEL AULA (GET /api/estado.php)
  // =========================================================================
  servidorLocal.on("/api/estado.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    int aulaSolicitada = servidorLocal.hasArg("aula_id")
                             ? servidorLocal.arg("aula_id").toInt()
                             : 0;
    int aulaId = resolverAulaIdPermitida(indiceUsr, aulaSolicitada);
    int indiceAula = buscarIndiceAula(aulaId);
    if (indiceAula < 0) {
      responderErrorJson(404, "Aula no encontrada");
      return;
    }

    RegistroAula &aula = bdAulas[indiceAula];
    bool esEstaPlaca = (aula.id == ID_AULA_LOCAL);

    CA_DOC_JSON(doc, 1536);
    doc["ok"] = true;
    doc["aula_id"] = aula.id;
    doc["aula_nombre"] = aula.nombre;
    doc["aula_ubicacion"] = aula.ubicacion;

    JsonObject hardware = CA_DEFINIR_OBJ(doc, "hardware");
    hardware["marca_aire"] = aula.marcaAire;
    hardware["protocolo_aire"] = aula.protoAire;
    hardware["marca_proyector"] = aula.marcaProy;
    hardware["protocolo_proyector"] = aula.protoProy;

    doc["esp32_online"] = esEstaPlaca;
    doc["luces"] = aula.luces;
    doc["luces_deseadas"] = aula.luces;
    doc["luces_reales"] = esEstaPlaca ? estadoLucesReal : aula.luces;
    doc["aire_encendido"] = aula.aireEncendido;
    doc["aire_temp"] = aula.aireTemp;
    doc["aire_modo"] = aula.aireModo;
    doc["aire_fan"] = aula.aireVentilador;
    doc["aire_swing"] = aula.aireOscilacion;
    doc["proyector_encendido"] = aula.proyEncendido;
    doc["proyector_fuente"] = aula.proyFuente;
    doc["proyector_freeze"] = aula.proyCongelado;
    doc["proyector_mute"] = aula.proySilencio;
    doc["proyector_volumen"] = aula.proyVolumen;
    doc["ip"] = esEstaPlaca ? obtenerIpActiva() : "";
    doc["rssi"] = esEstaPlaca ? obtenerSenalWifiActiva() : 0;
    doc["uptime"] = esEstaPlaca ? (unsigned long)(millis() / 1000) : 0UL;
    doc["version_fw"] = VERSION_FIRMWARE;
    doc["segundos_desde_contacto"] = esEstaPlaca ? 0 : 9999;
    doc["comandos_ir_pendientes"] = segundoPulsoEpsonPendiente ? 1 : 0;
    doc["hora_servidor"] = obtenerFechaHoraISO();

    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 4. API ILUMINACION (POST /api/luces.php)
  // =========================================================================
  servidorLocal.on("/api/luces.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    int estado = cuerpo["estado"] | (cuerpo["luces"] | -1);
    if (estado != 0 && estado != 1) {
      responderErrorJson(422, "Valor de estado invalido (use 0 o 1)");
      return;
    }

    int aulaId = resolverAulaIdPermitida(indiceUsr, cuerpo["aula_id"] | 0);
    int indiceAula = buscarIndiceAula(aulaId);
    if (indiceAula < 0) {
      responderErrorJson(404, "Aula no encontrada");
      return;
    }

    bdAulas[indiceAula].luces = estado;
    aplicarHardwareLuces(aulaId, estado);

    registrarEventoLocal("panel", "CAMBIO_LUCES",
                         "Luces cambiadas a " +
                             String(estado == 1 ? "ENCENDER" : "APAGAR") +
                             " por " + bdUsuarios[indiceUsr].usuario + " (" +
                             bdAulas[indiceAula].nombre + ")",
                         aulaId);

    CA_DOC_JSON(res, 256);
    res["ok"] = true;
    res["aula_id"] = aulaId;
    res["mensaje"] = (estado == 1) ? "Luces ENCENDIDAS" : "Luces APAGADAS";
    res["luces"] = estado;
    res["luces_deseadas"] = estado;
    res["luces_reales"] = estado;
    String salida;
    serializeJson(res, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 5. API AIRE ACONDICIONADO (POST /api/aire.php)
  // =========================================================================
  servidorLocal.on("/api/aire.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    int aulaId = resolverAulaIdPermitida(indiceUsr, cuerpo["aula_id"] | 0);
    int indiceAula = buscarIndiceAula(aulaId);
    if (indiceAula < 0) {
      responderErrorJson(404, "Aula no encontrada");
      return;
    }

    RegistroAula &aula = bdAulas[indiceAula];
    String accion = aMinusculasRecortado(cuerpo["accion"] | "");
    if (accion == "apagar") {
      aula.aireEncendido = 0;
    } else if (accion == "prender" || accion == "encender") {
      aula.aireEncendido = 1;
    } else if (!cuerpo["encendido"].isNull()) {
      aula.aireEncendido = (cuerpo["encendido"].as<int>() == 1) ? 1 : 0;
    } else {
      aula.aireEncendido = 1;
    }

    if (!cuerpo["temp"].isNull())
      aula.aireTemp = constrain(cuerpo["temp"].as<int>(), 16, 30);
    if (!cuerpo["modo"].isNull())
      aula.aireModo = cuerpo["modo"].as<String>();
    if (!cuerpo["fan"].isNull())
      aula.aireVentilador = cuerpo["fan"].as<String>();
    if (!cuerpo["swing"].isNull())
      aula.aireOscilacion = cuerpo["swing"].as<int>() ? 1 : 0;

    String accionIr = (aula.aireEncendido == 1) ? "prender" : "apagar";
    emitirIrDispositivo(aulaId, "aire", accionIr);

    String resumen =
        (aula.aireEncendido == 0)
            ? ("Aire acondicionado APAGADO (" + aula.nombre + ")")
            : ("Aire acondicionado ENCENDIDO (" + aula.nombre + ")");
    registrarEventoLocal("panel", "CONTROL_AIRE",
                         resumen + " por " + bdUsuarios[indiceUsr].usuario,
                         aulaId);

    CA_DOC_JSON(res, 512);
    res["ok"] = true;
    res["aula_id"] = aulaId;
    res["mensaje"] = resumen;
    res["dispositivo"] = "aire";
    res["accion"] = accionIr;
    res["aire_encendido"] = aula.aireEncendido;
    res["aire_temp"] = aula.aireTemp;
    res["aire_modo"] = aula.aireModo;
    res["aire_fan"] = aula.aireVentilador;
    res["aire_swing"] = aula.aireOscilacion;
    res["marca_aire"] = "BGH";
    res["protocolo_aire"] = "COOLIX";
    String salida;
    serializeJson(res, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 6. API PROYECTOR MULTIMEDIA (POST /api/proyector.php)
  // =========================================================================
  servidorLocal.on("/api/proyector.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    int aulaId = resolverAulaIdPermitida(indiceUsr, cuerpo["aula_id"] | 0);
    int indiceAula = buscarIndiceAula(aulaId);
    if (indiceAula < 0) {
      responderErrorJson(404, "Aula no encontrada");
      return;
    }

    RegistroAula &aula = bdAulas[indiceAula];
    String accion = aMinusculasRecortado(cuerpo["accion"] | "");
    if (accion.length() == 0) {
      if (!cuerpo["valor"].isNull())
        accion = "set_volumen";
      else if (!cuerpo["fuente"].isNull())
        accion = "fuente";
      else
        accion = "prender";
    }

    String accionIr = accion;
    String detalle = "";

    if (accion == "prender" || accion == "encender") {
      aula.proyEncendido = 1;
      aula.proyCongelado = 0;
      aula.proySilencio = 0;
      accionIr = "prender";
      detalle = "Proyector ENCENDIDO (" + aula.proyFuente + ")";
    } else if (accion == "apagar") {
      aula.proyEncendido = 0;
      aula.proyCongelado = 0;
      aula.proySilencio = 0;
      accionIr = "apagar";
      detalle = "Proyector APAGADO (doble pulso Epson)";
    } else if (accion == "hdmi1" || accion == "hdmi2" || accion == "vga") {
      aula.proyFuente = accion;
      aula.proyEncendido = 1;
      accionIr = accion;
      detalle = "Fuente cambiada a " + accion;
    } else if (accion == "fuente") {
      String fuente = aMinusculasRecortado(cuerpo["fuente"] | "hdmi1");
      if (fuente != "hdmi1" && fuente != "hdmi2" && fuente != "vga") {
        responderErrorJson(422, "Fuente invalida");
        return;
      }
      aula.proyFuente = fuente;
      aula.proyEncendido = 1;
      accionIr = fuente;
      detalle = "Fuente cambiada a " + fuente;
    } else if (accion == "freeze") {
      aula.proyCongelado = aula.proyCongelado ? 0 : 1;
      aula.proyEncendido = 1;
      accionIr = "freeze";
      detalle = aula.proyCongelado ? "Imagen CONGELADA" : "Imagen REANUDADA";
    } else if (accion == "av_mute") {
      aula.proySilencio = aula.proySilencio ? 0 : 1;
      aula.proyEncendido = 1;
      accionIr = "av_mute";
      detalle = aula.proySilencio ? "Pantalla en Negro ACTIVADA"
                                  : "Pantalla en Negro DESACTIVADA";
    } else if (accion == "vol_mas" || accion == "subir") {
      aula.proyVolumen = min(100, aula.proyVolumen + 5);
      accionIr = "vol_mas";
      detalle = "Volumen subido a " + String(aula.proyVolumen) + "%";
    } else if (accion == "vol_menos" || accion == "bajar") {
      aula.proyVolumen = max(0, aula.proyVolumen - 5);
      accionIr = "vol_menos";
      detalle = "Volumen bajado a " + String(aula.proyVolumen) + "%";
    } else if (accion == "vol_mute" || accion == "mute") {
      if (aula.proyVolumen == 0) {
        aula.proyVolumen = 50;
        accionIr = "vol_mas";
        detalle = "Audio restaurado (50%)";
      } else {
        aula.proyVolumen = 0;
        accionIr = "vol_mute";
        detalle = "Audio silenciado";
      }
    } else if (accion == "set_volumen" || accion == "volumen") {
      int nuevoVol = constrain(
          cuerpo["valor"] | (cuerpo["volumen"] | aula.proyVolumen), 0, 100);
      if (nuevoVol == 0)
        accionIr = "vol_mute";
      else if (nuevoVol < aula.proyVolumen)
        accionIr = "vol_menos";
      else
        accionIr = "vol_mas";
      aula.proyVolumen = nuevoVol;
      detalle = (nuevoVol == 0)
                    ? "Audio silenciado"
                    : ("Volumen ajustado a " + String(nuevoVol) + "%");
    } else {
      responderErrorJson(400, "Accion de proyector no reconocida");
      return;
    }

    emitirIrDispositivo(aulaId, "proyector", accionIr);
    registrarEventoLocal("panel", "CONTROL_PROYECTOR",
                         detalle + " por " + bdUsuarios[indiceUsr].usuario +
                             " (" + aula.nombre + ")",
                         aulaId);

    CA_DOC_JSON(res, 512);
    res["ok"] = true;
    res["aula_id"] = aulaId;
    res["mensaje"] = detalle;
    res["dispositivo"] = "proyector";
    res["accion"] = accionIr;
    res["proyector_encendido"] = aula.proyEncendido;
    res["proyector_fuente"] = aula.proyFuente;
    res["proyector_freeze"] = aula.proyCongelado;
    res["proyector_mute"] = aula.proySilencio;
    res["proyector_volumen"] = aula.proyVolumen;
    String salida;
    serializeJson(res, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 7. API ESCENAS RAPIDAS DEL AULA (POST /api/escenas.php)
  // =========================================================================
  servidorLocal.on("/api/escenas.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String escena = aMinusculasRecortado(cuerpo["escena"] | "");
    if (escena == "proyeccion")
      escena = "modo_proyeccion";

    int aulaId = resolverAulaIdPermitida(indiceUsr, cuerpo["aula_id"] | 0);
    int indiceAula = buscarIndiceAula(aulaId);
    if (indiceAula < 0) {
      responderErrorJson(404, "Aula no encontrada");
      return;
    }
    RegistroAula &aula = bdAulas[indiceAula];

    CA_DOC_JSON(res, 512);
    res["ok"] = true;
    res["aula_id"] = aulaId;
    res["escena"] = escena;

    if (escena == "modo_proyeccion") {
      aula.luces = 0;
      aula.proyEncendido = 1;
      aula.proyCongelado = 0;
      aula.proySilencio = 0;
      aplicarHardwareLuces(aulaId, 0);
      emitirIrDispositivo(aulaId, "proyector", "prender");
      String msg = "Escena 'Modo Proyección' activada en " + aula.nombre +
                   ": luces apagadas y proyector encendido";
      registrarEventoLocal("panel", "ESCENA_MODO_PROYECCION",
                           msg + " por " + bdUsuarios[indiceUsr].usuario,
                           aulaId);
      res["mensaje"] = msg;
      res["luces"] = 0;
      res["proyector_encendido"] = 1;
    } else if (escena == "iniciar_clase") {
      int temp = constrain(
          cuerpo["aire_temp"] | (cuerpo["pref_aire_temp"] | 24), 16, 30);
      String modo = cuerpo["aire_modo"] | (cuerpo["pref_aire_modo"] | "frio");
      aula.luces = 1;
      aula.aireEncendido = 1;
      aula.aireTemp = temp;
      aula.aireModo = modo;
      aula.aireVentilador = "auto";
      aula.aireOscilacion = 1;
      aplicarHardwareLuces(aulaId, 1);
      emitirIrDispositivo(aulaId, "aire", "prender");
      String msg = "Escena 'Iniciar Clase' activada en " + aula.nombre +
                   ": luces y aire encendidos";
      registrarEventoLocal("panel", "ESCENA_INICIAR_CLASE",
                           msg + " por " + bdUsuarios[indiceUsr].usuario,
                           aulaId);
      res["mensaje"] = msg;
      res["luces"] = 1;
      res["aire_encendido"] = 1;
      res["aire_temp"] = temp;
      res["aire_modo"] = modo;
    } else if (escena == "cerrar_aula") {
      apagarTodoEnAulaLocal(aulaId, "panel", bdUsuarios[indiceUsr].usuario);
      String msg = "Escena 'Cerrar Aula' ejecutada en " + aula.nombre +
                   ": luces, aire y proyector apagados";
      registrarEventoLocal("panel", "ESCENA_CERRAR_AULA",
                           msg + " por " + bdUsuarios[indiceUsr].usuario,
                           aulaId);
      res["mensaje"] = msg;
      res["luces"] = 0;
      res["aire_encendido"] = 0;
      res["proyector_encendido"] = 0;
    } else {
      responderErrorJson(400, "Escena invalida");
      return;
    }

    String salida;
    serializeJson(res, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 8. API COMANDO INFRARROJO GENERICO (POST /api/ir.php)
  // =========================================================================
  servidorLocal.on("/api/ir.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String disp = aMinusculasRecortado(cuerpo["dispositivo"] | "");
    String acc = aMinusculasRecortado(cuerpo["accion"] | "");
    int aulaId = resolverAulaIdPermitida(indiceUsr, cuerpo["aula_id"] | 0);
    if (disp.length() == 0 || acc.length() == 0) {
      responderErrorJson(400, "Dispositivo y accion son obligatorios");
      return;
    }
    emitirIrDispositivo(aulaId, disp, acc);
    registrarEventoLocal("panel", "COMANDO_IR",
                         "IR " + disp + " -> " + acc + " por " +
                             bdUsuarios[indiceUsr].usuario,
                         aulaId);
    responderJson(
        200, "{\"ok\":true,\"mensaje\":\"Comando IR ejecutado localmente\"}");
  });

  // =========================================================================
  // 9. API GESTION DE AULAS Y ESPACIOS (GET y POST /api/aulas.php)
  // =========================================================================
  servidorLocal.on("/api/aulas.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    RegistroUsuario &usr = bdUsuarios[indiceUsr];
    bool esAdmin = (usr.rol == "admin");

    CA_DOC_JSON(doc, 8192);
    doc["ok"] = true;
    doc["es_admin"] = esAdmin;
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "aulas");

    int total = 0;
    for (int i = 0; i < bdTotalAulas; i++) {
      RegistroAula &aula = bdAulas[i];
      if (!esAdmin && aula.id != usr.aulaId)
        continue;

      total++;
      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = aula.id;
      obj["nombre"] = aula.nombre;
      obj["tipo"] = aula.tipo;
      obj["ubicacion"] = aula.ubicacion;
      int indiceCuenta = buscarIndiceUsuarioPorAula(aula.id);
      obj["usuario_acceso"] =
          (indiceCuenta >= 0) ? bdUsuarios[indiceCuenta].usuario : aula.nombre;
      obj["activa"] = aula.activa ? 1 : 0;
      obj["online"] = (aula.id == ID_AULA_LOCAL);
      obj["rssi_wifi"] =
          (aula.id == ID_AULA_LOCAL) ? obtenerSenalWifiActiva() : 0;
      obj["uptime_seg"] =
          (aula.id == ID_AULA_LOCAL) ? (unsigned long)(millis() / 1000) : 0UL;

      JsonObject hardware = CA_DEFINIR_OBJ(obj, "hardware");
      hardware["marca_aire"] = aula.marcaAire;
      hardware["protocolo_aire"] = aula.protoAire;
      hardware["marca_proyector"] = aula.marcaProy;
      hardware["protocolo_proyector"] = aula.protoProy;

      JsonObject estado = CA_DEFINIR_OBJ(obj, "estado");
      estado["luces"] = aula.luces;
      estado["aire_encendido"] = aula.aireEncendido;
      estado["aire_temp"] = aula.aireTemp;
      estado["aire_modo"] = aula.aireModo;
      estado["aire_fan"] = aula.aireVentilador;
      estado["aire_swing"] = aula.aireOscilacion;
      estado["proyector_encendido"] = aula.proyEncendido;
      estado["proyector_fuente"] = aula.proyFuente;
      estado["proyector_freeze"] = aula.proyCongelado;
      estado["proyector_mute"] = aula.proySilencio;
      estado["proyector_volumen"] = aula.proyVolumen;
    }
    doc["total"] = total;

    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/aulas.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 1024);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String operacion = aMinusculasRecortado(cuerpo["operacion"] | "");
    int aulaId = cuerpo["aula_id"] | (cuerpo["id"] | 0);
    String aulaIdTexto = cuerpo["aula_id"] | "";
    bool esAdmin = (bdUsuarios[indiceUsr].rol == "admin");

    if (operacion == "apagar_todo") {
      if (aulaId == 0 || aulaIdTexto.equalsIgnoreCase("todas")) {
        if (!esAdmin) {
          responderErrorJson(403, "Solo administradores");
          return;
        }
        int afectadas = apagarServicioGlobalLocal(
            "todo", "panel", bdUsuarios[indiceUsr].usuario);
        CA_DOC_JSON(res, 256);
        res["ok"] = true;
        res["mensaje"] = "Se apagaron todos los equipos en " +
                         String(afectadas) + " espacios activos";
        res["aulas_afectadas"] = afectadas;
        String salida;
        serializeJson(res, salida);
        responderJson(200, salida);
        return;
      }
      int idDestino = resolverAulaIdPermitida(indiceUsr, aulaId);
      apagarTodoEnAulaLocal(idDestino, "panel", bdUsuarios[indiceUsr].usuario);
      CA_DOC_JSON(res, 256);
      res["ok"] = true;
      res["mensaje"] =
          "Apagado total ejecutado en el aula #" + String(idDestino);
      res["aula_id"] = idDestino;
      String salida;
      serializeJson(res, salida);
      responderJson(200, salida);
      return;
    }

    if (!esAdmin) {
      responderErrorJson(403, "Requiere rol administrador");
      return;
    }

    if (operacion == "apagar_servicio") {
      String servicio = aMinusculasRecortado(cuerpo["servicio"] | "");
      if (servicio != "luces" && servicio != "aire" &&
          servicio != "proyector" && servicio != "todo") {
        responderErrorJson(422, "Servicio invalido");
        return;
      }
      int afectadas = apagarServicioGlobalLocal(servicio, "panel",
                                                bdUsuarios[indiceUsr].usuario);
      CA_DOC_JSON(res, 256);
      res["ok"] = true;
      res["mensaje"] = "Apagado selectivo (" + servicio + ") ejecutado en " +
                       String(afectadas) + " espacios activos";
      res["aulas_afectadas"] = afectadas;
      String salida;
      serializeJson(res, salida);
      responderJson(200, salida);
      return;
    }

    if (operacion == "crear") {
      if (bdTotalAulas >= MAX_AULAS) {
        responderErrorJson(422, "Limite maximo de espacios en ESP32 alcanzado");
        return;
      }
      String nombre = cuerpo["nombre"] | "";
      nombre.trim();
      String tipo = cuerpo["tipo"] | "Aula";
      tipo.trim();
      String clave = cuerpo["password"] | "";
      clave.trim();
      if (nombre.length() < 2) {
        responderErrorJson(422, "Ingrese el nombre del espacio");
        return;
      }
      if (clave.length() == 0)
        clave = "aula123";

      String nombreNorm = normalizarCompacto(nombre);
      for (int i = 0; i < bdTotalUsuarios; i++) {
        if (normalizarCompacto(bdUsuarios[i].usuario) == nombreNorm) {
          responderErrorJson(422,
                             "Ya existe un espacio o cuenta con ese nombre");
          return;
        }
      }

      RegistroAula &aula = bdAulas[bdTotalAulas++];
      aula = RegistroAula();
      aula.id = bdSigAulaId++;
      aula.nombre = nombre;
      aula.tipo = (tipo.length() >= 2) ? tipo : "Aula";
      aula.activa = true;

      if (bdTotalUsuarios < MAX_USUARIOS) {
        RegistroUsuario &usr = bdUsuarios[bdTotalUsuarios++];
        usr = RegistroUsuario();
        usr.id = bdSigUsuarioId++;
        usr.aulaId = aula.id;
        usr.usuario = nombre;
        usr.claveHash = calcularHashSha256(clave);
        usr.nombreCompleto = nombre;
        usr.rol = "aula";
        usr.activo = true;
      }

      registrarEventoLocal("panel", "CREAR_AULA",
                           "Espacio '" + nombre + "' (" + aula.tipo +
                               ") creado por " + bdUsuarios[indiceUsr].usuario,
                           aula.id);
      guardarBaseDeDatos();

      CA_DOC_JSON(res, 384);
      res["ok"] = true;
      res["mensaje"] = "Espacio '" + nombre + "' (" + aula.tipo +
                       ") creado con usuario '" + nombre + "'";
      String salida;
      serializeJson(res, salida);
      responderJson(200, salida);
      return;
    }

    if (operacion == "editar") {
      int indiceAula = buscarIndiceAula(aulaId);
      if (indiceAula < 0) {
        responderErrorJson(404, "Aula no encontrada");
        return;
      }
      String nombre = cuerpo["nombre"] | "";
      nombre.trim();
      String tipo = cuerpo["tipo"] | "Aula";
      tipo.trim();
      String clave = cuerpo["password"] | "";
      clave.trim();
      if (nombre.length() < 2) {
        responderErrorJson(422, "Nombre invalido");
        return;
      }

      bdAulas[indiceAula].nombre = nombre;
      bdAulas[indiceAula].tipo = (tipo.length() >= 2) ? tipo : "Aula";

      int indiceCuenta = buscarIndiceUsuarioPorAula(aulaId);
      if (indiceCuenta >= 0) {
        bdUsuarios[indiceCuenta].usuario = nombre;
        bdUsuarios[indiceCuenta].nombreCompleto = nombre;
        if (clave.length() >= 4)
          bdUsuarios[indiceCuenta].claveHash = calcularHashSha256(clave);
      }

      registrarEventoLocal("panel", "EDITAR_AULA",
                           "Espacio #" + String(aulaId) + " actualizado a '" +
                               nombre + "' por " +
                               bdUsuarios[indiceUsr].usuario,
                           aulaId);
      guardarBaseDeDatos();
      responderJson(
          200,
          "{\"ok\":true,\"mensaje\":\"Espacio actualizado correctamente\"}");
      return;
    }

    if (operacion == "toggle_activa") {
      int indiceAula = buscarIndiceAula(aulaId);
      if (indiceAula < 0) {
        responderErrorJson(404, "Aula no encontrada");
        return;
      }
      bdAulas[indiceAula].activa = !bdAulas[indiceAula].activa;
      int indiceCuenta = buscarIndiceUsuarioPorAula(aulaId);
      if (indiceCuenta >= 0)
        bdUsuarios[indiceCuenta].activo = bdAulas[indiceAula].activa;

      String estadoTxt =
          bdAulas[indiceAula].activa ? "activada" : "desactivada";
      registrarEventoLocal("panel", "ESTADO_AULA",
                           "Espacio '" + bdAulas[indiceAula].nombre + "' " +
                               estadoTxt + " por " +
                               bdUsuarios[indiceUsr].usuario,
                           aulaId);
      guardarBaseDeDatos();
      responderJson(200, "{\"ok\":true,\"mensaje\":\"Espacio " + estadoTxt +
                             "\",\"activa\":" +
                             String(bdAulas[indiceAula].activa ? 1 : 0) + "}");
      return;
    }

    if (operacion == "eliminar") {
      if (aulaId <= 1) {
        responderErrorJson(422, "No se puede eliminar el Aula principal (#1)");
        return;
      }
      int indiceAula = buscarIndiceAula(aulaId);
      if (indiceAula < 0) {
        responderErrorJson(404, "Aula no encontrada");
        return;
      }
      String nombre = bdAulas[indiceAula].nombre;
      for (int i = indiceAula; i < bdTotalAulas - 1; i++)
        bdAulas[i] = bdAulas[i + 1];
      bdTotalAulas--;

      int indiceCuenta = buscarIndiceUsuarioPorAula(aulaId);
      if (indiceCuenta >= 0) {
        for (int i = indiceCuenta; i < bdTotalUsuarios - 1; i++)
          bdUsuarios[i] = bdUsuarios[i + 1];
        bdTotalUsuarios--;
      }

      registrarEventoLocal("panel", "ELIMINAR_AULA",
                           "Espacio '" + nombre + "' eliminado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Espacio '" + nombre + "' eliminado correctamente");
      return;
    }

    responderErrorJson(400, "Operacion no valida en /api/aulas");
  });

  // =========================================================================
  // 10. API TIPOS DE ESPACIO (GET y POST /api/tipos_espacio.php)
  // =========================================================================
  servidorLocal.on("/api/tipos_espacio.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(doc, 2048);
    doc["ok"] = true;
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "tipos");
    for (int i = 0; i < bdTotalTipos; i++) {
      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = bdTipos[i].id;
      obj["nombre"] = bdTipos[i].nombre;
      obj["icono"] = bdTipos[i].icono;
    }
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/tipos_espacio.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String operacion = aMinusculasRecortado(cuerpo["operacion"] | "crear");
    if (operacion == "crear") {
      if (bdTotalTipos >= MAX_TIPOS) {
        responderErrorJson(422, "Limite maximo de tipos alcanzado");
        return;
      }
      String nombre = cuerpo["nombre"] | "";
      nombre.trim();
      String icono = cuerpo["icono"] | "ico-edificio";
      icono.trim();
      if (nombre.length() < 2) {
        responderErrorJson(422, "Nombre muy corto");
        return;
      }
      for (int i = 0; i < bdTotalTipos; i++) {
        if (aMinusculasRecortado(bdTipos[i].nombre) ==
            aMinusculasRecortado(nombre)) {
          responderErrorJson(422, "Ya existe el tipo '" + nombre + "'");
          return;
        }
      }
      RegistroTipo &tipo = bdTipos[bdTotalTipos++];
      tipo.id = bdSigTipoId++;
      tipo.nombre = nombre;
      tipo.icono = icono;
      registrarEventoLocal("panel", "CREAR_TIPO_ESPACIO",
                           "Tipo '" + nombre + "' creado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Tipo de espacio '" + nombre + "' agregado");
      return;
    }

    if (operacion == "eliminar") {
      int id = cuerpo["id"] | 0;
      int indiceTipo = -1;
      for (int i = 0; i < bdTotalTipos; i++)
        if (bdTipos[i].id == id) {
          indiceTipo = i;
          break;
        }
      if (indiceTipo < 0) {
        responderErrorJson(404, "Tipo no encontrado");
        return;
      }
      if (aMinusculasRecortado(bdTipos[indiceTipo].nombre) == "aula") {
        responderErrorJson(422, "No se puede eliminar 'Aula'");
        return;
      }
      for (int i = 0; i < bdTotalAulas; i++) {
        if (bdAulas[i].tipo == bdTipos[indiceTipo].nombre) {
          responderErrorJson(422, "Hay espacios asignados a ese tipo");
          return;
        }
      }
      String nombre = bdTipos[indiceTipo].nombre;
      for (int i = indiceTipo; i < bdTotalTipos - 1; i++)
        bdTipos[i] = bdTipos[i + 1];
      bdTotalTipos--;
      registrarEventoLocal("panel", "ELIMINAR_TIPO_ESPACIO",
                           "Tipo '" + nombre + "' eliminado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Tipo '" + nombre + "' eliminado");
      return;
    }

    responderErrorJson(400, "Operacion no soportada");
  });

  // =========================================================================
  // 11. API HORARIOS DE CIERRE AUTOMATICO (GET y POST /api/horarios.php)
  // =========================================================================
  servidorLocal.on("/api/horarios.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(doc, 3072);
    doc["ok"] = true;
    doc["hora_servidor"] = obtenerHoraHHMM();
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "horarios");
    for (int i = 0; i < bdTotalHorarios; i++) {
      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = bdHorarios[i].id;
      obj["nombre"] = bdHorarios[i].nombre;
      obj["hora"] = bdHorarios[i].hora;
      obj["dias"] = bdHorarios[i].dias;
      obj["accion"] = bdHorarios[i].accion;
      obj["activo"] = bdHorarios[i].activo ? 1 : 0;
      obj["ultima_ejecucion"] = bdHorarios[i].ultimaEjecucion;
    }
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/horarios.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String operacion = aMinusculasRecortado(cuerpo["operacion"] | "crear");
    if (operacion == "crear") {
      if (bdTotalHorarios >= MAX_HORARIOS) {
        responderErrorJson(422, "Limite maximo de horarios alcanzado");
        return;
      }
      String nombre = cuerpo["nombre"] | "";
      nombre.trim();
      String hora = cuerpo["hora"] | "18:30";
      hora.trim();
      String dias = cuerpo["dias"] | "1,2,3,4,5";
      dias.trim();
      String accion = aMinusculasRecortado(cuerpo["accion"] | "todo");
      if (nombre.length() < 2) {
        responderErrorJson(422, "Ingrese un nombre para el horario");
        return;
      }
      if (hora.length() != 5 || hora.charAt(2) != ':') {
        responderErrorJson(422, "Formato HH:MM invalido");
        return;
      }
      if (accion != "todo" && accion != "luces" && accion != "aire" &&
          accion != "proyector")
        accion = "todo";

      RegistroHorario &hor = bdHorarios[bdTotalHorarios++];
      hor.id = bdSigHorarioId++;
      hor.nombre = nombre;
      hor.hora = hora;
      hor.dias = dias;
      hor.accion = accion;
      hor.activo = true;
      hor.ultimaEjecucion = "";

      registrarEventoLocal("panel", "CREAR_HORARIO",
                           "Horario '" + nombre + "' (" + hora + ", " + accion +
                               ") creado por " + bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Horario '" + nombre + "' (" + hora +
                            ") guardado correctamente");
      return;
    }

    int id = cuerpo["id"] | 0;
    int indiceHor = -1;
    for (int i = 0; i < bdTotalHorarios; i++)
      if (bdHorarios[i].id == id) {
        indiceHor = i;
        break;
      }
    if (indiceHor < 0) {
      responderErrorJson(404, "Horario no encontrado");
      return;
    }

    if (operacion == "toggle") {
      bdHorarios[indiceHor].activo = !bdHorarios[indiceHor].activo;
      guardarBaseDeDatos();
      responderJson(200, "{\"ok\":true,\"activo\":" +
                             String(bdHorarios[indiceHor].activo ? 1 : 0) +
                             "}");
      return;
    }
    if (operacion == "eliminar") {
      String nombre = bdHorarios[indiceHor].nombre;
      for (int i = indiceHor; i < bdTotalHorarios - 1; i++)
        bdHorarios[i] = bdHorarios[i + 1];
      bdTotalHorarios--;
      registrarEventoLocal("panel", "ELIMINAR_HORARIO",
                           "Horario '" + nombre + "' eliminado", 0);
      guardarBaseDeDatos();
      responderExitoMensaje("Horario '" + nombre + "' eliminado");
      return;
    }
    if (operacion == "ejecutar_ahora") {
      int afectadas = apagarServicioGlobalLocal(
          bdHorarios[indiceHor].accion, "panel", bdUsuarios[indiceUsr].usuario,
          "Ejecución manual de horario '" + bdHorarios[indiceHor].nombre + "'");
      responderExitoMensaje("Regla '" + bdHorarios[indiceHor].nombre +
                            "' ejecutada en " + String(afectadas) +
                            " espacios");
      return;
    }
    responderErrorJson(400, "Operacion no soportada");
  });

  // =========================================================================
  // 12. API USUARIOS ADMINISTRADORES (GET y POST /api/usuarios.php)
  // =========================================================================
  servidorLocal.on("/api/usuarios.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(doc, 4096);
    doc["ok"] = true;
    doc["total"] = bdTotalUsuarios;
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "usuarios");
    for (int i = 0; i < bdTotalUsuarios; i++) {
      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = bdUsuarios[i].id;
      obj["usuario"] = bdUsuarios[i].usuario;
      obj["nombre_completo"] = bdUsuarios[i].nombreCompleto;
      obj["rol"] = bdUsuarios[i].rol;
      obj["aula_id"] = bdUsuarios[i].aulaId;
      obj["activo"] = bdUsuarios[i].activo ? 1 : 0;
      obj["aulas_permitidas"] =
          (bdUsuarios[i].rol == "admin")
              ? "todas"
              : ("[" + String(bdUsuarios[i].aulaId) + "]");
    }
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/usuarios.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(cuerpo, 768);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String operacion = aMinusculasRecortado(cuerpo["operacion"] | "crear");
    int id = cuerpo["id"] | 0;
    int miId = bdUsuarios[indiceUsr].id;

    if (operacion == "eliminar") {
      if (id <= 0 || id == miId) {
        responderErrorJson(422, "No puede eliminar su propio usuario activo");
        return;
      }
      int indiceObjetivo = buscarIndiceUsuario(id);
      if (indiceObjetivo < 0) {
        responderErrorJson(404, "Usuario no encontrado");
        return;
      }
      String nombreUsr = bdUsuarios[indiceObjetivo].usuario;
      for (int i = indiceObjetivo; i < bdTotalUsuarios - 1; i++)
        bdUsuarios[i] = bdUsuarios[i + 1];
      bdTotalUsuarios--;
      registrarEventoLocal("panel", "ELIMINAR_USUARIO",
                           "Usuario '" + nombreUsr + "' eliminado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Usuario '" + nombreUsr + "' eliminado");
      return;
    }

    if (operacion == "toggle_activo") {
      if (id <= 0 || id == miId) {
        responderErrorJson(422, "No puede desactivar su propio usuario activo");
        return;
      }
      int indiceObjetivo = buscarIndiceUsuario(id);
      if (indiceObjetivo < 0) {
        responderErrorJson(404, "Usuario no encontrado");
        return;
      }
      bdUsuarios[indiceObjetivo].activo = !bdUsuarios[indiceObjetivo].activo;
      guardarBaseDeDatos();
      responderJson(200, "{\"ok\":true,\"activo\":" +
                             String(bdUsuarios[indiceObjetivo].activo ? 1 : 0) +
                             "}");
      return;
    }

    String usuario = cuerpo["usuario"] | "";
    usuario.trim();
    String nombre = cuerpo["nombre_completo"] | "";
    nombre.trim();
    String clave = cuerpo["password"] | "";
    String rol = aMinusculasRecortado(cuerpo["rol"] | "admin");
    if (nombre.length() < 2) {
      responderErrorJson(422, "Ingrese el nombre completo");
      return;
    }

    if (id > 0) {
      int indiceObjetivo = buscarIndiceUsuario(id);
      if (indiceObjetivo < 0) {
        responderErrorJson(404, "Usuario no encontrado");
        return;
      }
      if (usuario.length() >= 3)
        bdUsuarios[indiceObjetivo].usuario = usuario;
      bdUsuarios[indiceObjetivo].nombreCompleto = nombre;
      if (clave.length() > 0) {
        if (clave.length() < 4) {
          responderErrorJson(422,
                             "La contraseña debe tener al menos 4 caracteres");
          return;
        }
        bdUsuarios[indiceObjetivo].claveHash = calcularHashSha256(clave);
      }
      registrarEventoLocal(
          "panel", "EDITAR_USUARIO",
          "Usuario '" + bdUsuarios[indiceObjetivo].usuario + "' editado", 0);
      guardarBaseDeDatos();
      responderExitoMensaje("Usuario actualizado exitosamente");
      return;
    } else {
      if (bdTotalUsuarios >= MAX_USUARIOS) {
        responderErrorJson(422, "Limite maximo de usuarios alcanzado");
        return;
      }
      if (usuario.length() < 3) {
        responderErrorJson(422, "Usuario invalido (minimo 3 caracteres)");
        return;
      }
      if (clave.length() < 4) {
        responderErrorJson(422, "Contraseña minima de 4 caracteres");
        return;
      }
      for (int i = 0; i < bdTotalUsuarios; i++) {
        if (aMinusculasRecortado(bdUsuarios[i].usuario) ==
            aMinusculasRecortado(usuario)) {
          responderErrorJson(422, "El usuario '" + usuario + "' ya existe");
          return;
        }
      }
      RegistroUsuario &usr = bdUsuarios[bdTotalUsuarios++];
      usr = RegistroUsuario();
      usr.id = bdSigUsuarioId++;
      usr.aulaId = 0;
      usr.usuario = usuario;
      usr.claveHash = calcularHashSha256(clave);
      usr.nombreCompleto = nombre;
      usr.rol = (rol == "admin" || rol == "aula") ? rol : "admin";
      usr.activo = true;
      registrarEventoLocal("panel", "CREAR_USUARIO",
                           "Administrador '" + usuario + "' creado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      guardarBaseDeDatos();
      responderExitoMensaje("Usuario '" + usuario + "' creado exitosamente");
      return;
    }
  });

  // =========================================================================
  // 13. API REGISTRO DE EVENTOS Y EXPORTACION EXCEL CSV (GET /api/log.php)
  // =========================================================================
  servidorLocal.on("/api/log.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    bool exportarCsv = servidorLocal.hasArg("export") &&
                       servidorLocal.arg("export").equalsIgnoreCase("csv");
    bool filtrarAula = servidorLocal.hasArg("aula_id") &&
                       servidorLocal.arg("aula_id").length() > 0;
    int filtroAulaId = filtrarAula ? servidorLocal.arg("aula_id").toInt() : -1;
    String filtroEvento =
        servidorLocal.hasArg("evento")
            ? aMinusculasRecortado(servidorLocal.arg("evento"))
            : "";
    String filtroTexto = servidorLocal.hasArg("q")
                             ? aMinusculasRecortado(servidorLocal.arg("q"))
                             : "";

    if (exportarCsv) {
      String csv = "\xEF\xBB\xBF";
      csv += "Fecha y Hora;Espacio / Aula;Origen;Evento;Detalle\r\n";
      for (int i = bdTotalEventos - 1; i >= 0; i--) {
        RegistroEvento &ev = bdEventos[i];
        String nombreAula =
            (ev.aulaId > 0) ? obtenerNombreAula(ev.aulaId) : "General";
        if (filtrarAula && ev.aulaId != filtroAulaId)
          continue;
        if (filtroEvento.length() > 0 &&
            aMinusculasRecortado(ev.evento).indexOf(filtroEvento) < 0)
          continue;
        if (filtroTexto.length() > 0 &&
            aMinusculasRecortado(ev.detalle).indexOf(filtroTexto) < 0 &&
            aMinusculasRecortado(ev.evento).indexOf(filtroTexto) < 0 &&
            aMinusculasRecortado(nombreAula).indexOf(filtroTexto) < 0)
          continue;

        String det = ev.detalle;
        det.replace("\"", "'");
        csv += "\"" + ev.creadoEn + "\";\"" + nombreAula + "\";\"" + ev.origen +
               "\";\"" + ev.evento + "\";\"" + det + "\"\r\n";
      }
      servidorLocal.sendHeader(
          "Content-Disposition",
          "attachment; filename=\"historial_control_aula.csv\"");
      servidorLocal.sendHeader("Cache-Control", "no-store");
      servidorLocal.send(200, "text/csv; charset=utf-8", csv);
      return;
    }

    CA_DOC_JSON(doc, 10240);
    doc["ok"] = true;
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "eventos");
    int cantidad = 0;
    for (int i = bdTotalEventos - 1; i >= 0; i--) {
      RegistroEvento &ev = bdEventos[i];
      String nombreAula = (ev.aulaId > 0) ? obtenerNombreAula(ev.aulaId) : "";
      if (filtrarAula && ev.aulaId != filtroAulaId)
        continue;
      if (filtroEvento.length() > 0 &&
          aMinusculasRecortado(ev.evento).indexOf(filtroEvento) < 0)
        continue;
      if (filtroTexto.length() > 0 &&
          aMinusculasRecortado(ev.detalle).indexOf(filtroTexto) < 0 &&
          aMinusculasRecortado(ev.evento).indexOf(filtroTexto) < 0 &&
          aMinusculasRecortado(nombreAula).indexOf(filtroTexto) < 0)
        continue;

      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = ev.id;
      obj["aula_id"] = ev.aulaId;
      obj["aula_nombre"] = nombreAula;
      obj["origen"] = ev.origen;
      obj["evento"] = ev.evento;
      obj["detalle"] = ev.detalle;
      obj["creado_en"] = ev.creadoEn;
      cantidad++;
    }
    doc["total"] = cantidad;
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 14. API PERFIL PERSONAL Y CAMBIO DE CONTRASENA (POST /api/perfil.php)
  // =========================================================================
  servidorLocal.on("/api/perfil.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 512);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String operacion =
        aMinusculasRecortado(cuerpo["operacion"] | "actualizar_perfil");
    RegistroUsuario &usr = bdUsuarios[indiceUsr];

    if (operacion == "actualizar_perfil") {
      String nombre = cuerpo["nombre_completo"] | "";
      nombre.trim();
      if (nombre.length() < 2) {
        responderErrorJson(422, "El nombre debe tener al menos 2 caracteres");
        return;
      }
      usr.nombreCompleto = nombre;
      registrarEventoLocal("panel", "ACTUALIZAR_PERFIL",
                           "Usuario '" + usr.usuario +
                               "' cambio su nombre a '" + nombre + "'",
                           usr.aulaId);
      guardarBaseDeDatos();
      CA_DOC_JSON(res, 256);
      res["ok"] = true;
      res["mensaje"] = "Nombre actualizado correctamente";
      res["nombre_completo"] = nombre;
      String salida;
      serializeJson(res, salida);
      responderJson(200, salida);
      return;
    }

    if (operacion == "cambiar_password") {
      String actual = cuerpo["password_actual"] | "";
      String nueva = cuerpo["password_nueva"] | "";
      String confirmar = cuerpo["password_confirmar"] | "";
      if (calcularHashSha256(actual) != usr.claveHash) {
        responderErrorJson(422, "La contraseña actual es incorrecta");
        return;
      }
      if (nueva.length() < 4) {
        responderErrorJson(
            422, "La nueva contraseña debe tener al menos 4 caracteres");
        return;
      }
      if (confirmar.length() > 0 && nueva != confirmar) {
        responderErrorJson(422, "Las contraseñas nuevas no coinciden");
        return;
      }
      usr.claveHash = calcularHashSha256(nueva);
      registrarEventoLocal("panel", "CAMBIO_CLAVE_PROPIA",
                           "Usuario '" + usr.usuario + "' cambio su contraseña",
                           usr.aulaId);
      guardarBaseDeDatos();
      responderJson(
          200,
          "{\"ok\":true,\"mensaje\":\"Contraseña actualizada exitosamente\"}");
      return;
    }

    responderErrorJson(400, "Operacion no reconocida");
  });

  // =========================================================================
  // 15. API PREFERENCIAS DE APARIENCIA (POST /api/preferencias.php)
  // =========================================================================
  servidorLocal.on("/api/preferencias.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, false))
      return;

    CA_DOC_JSON(cuerpo, 1024);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    RegistroUsuario &usr = bdUsuarios[indiceUsr];
    if ((cuerpo["reset"] | 0) == 1) {
      usr.preferenciasJson = "";
    } else if (!cuerpo["preferencias"].isNull()) {
      String textoPrefs;
      serializeJson(cuerpo["preferencias"], textoPrefs);
      usr.preferenciasJson = textoPrefs;
    }
    guardarBaseDeDatos();
    responderJson(
        200,
        "{\"ok\":true,\"mensaje\":\"Preferencias guardadas en el ESP32\"}");
  });

  // =========================================================================
  // 16. API CAPTURAS INFRARROJAS LOCALES (GET /api/capturas.php)
  // =========================================================================
  servidorLocal.on("/api/capturas.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(doc, 2048);
    doc["ok"] = true;
    JsonArray arreglo = CA_DEFINIR_ARR(doc, "capturas");
    for (int i = bdTotalCapturas - 1; i >= 0; i--) {
      JsonObject obj = CA_AGREGAR_OBJ(arreglo);
      obj["id"] = bdCapturas[i].id;
      obj["aula_id"] = bdCapturas[i].aulaId;
      obj["aula_nombre"] = obtenerNombreAula(bdCapturas[i].aulaId);
      obj["protocolo"] = bdCapturas[i].protocolo;
      obj["valor"] = bdCapturas[i].valor;
      obj["bits"] = bdCapturas[i].bits;
      obj["creado_en"] = bdCapturas[i].creadoEn;
    }
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  // =========================================================================
  // 17. RUTAS RAPIDAS DE DIAGNOSTICO TECNICO
  // =========================================================================
  servidorLocal.on("/estado", HTTP_GET, []() {
    String json = "{\"ok\":true,\"modo\":\"autonomo_esp32\",\"luces\":" +
                  String(estadoLucesReal) + ",\"ip\":\"" + obtenerIpActiva() +
                  "\",\"ap_ip\":\"" + WiFi.softAPIP().toString() +
                  "\",\"rssi\":" + String(obtenerSenalWifiActiva()) +
                  ",\"uptime\":" + String(millis() / 1000) +
                  ",\"heap\":" + String(ESP.getFreeHeap()) + ",\"version\":\"" +
                  String(VERSION_FIRMWARE) + "\"}";
    responderJson(200, json);
  });

  servidorLocal.on("/test_ir", HTTP_GET, []() {
    emitirRafagaDiagnostico();
    responderJson(
        200, "{\"ok\":true,\"mensaje\":\"Rafaga IR completada (3 segundos)\"}");
  });

  // =========================================================================
  // 18. PORTAL CAUTIVO (ANDROID, iOS, WINDOWS) Y RESPUESTA CORS OPTIONS
  // =========================================================================
  auto redirigirPortal = []() {
    redirigirA("http://" + WiFi.softAPIP().toString() + "/login.php");
  };
  servidorLocal.on("/generate_204", HTTP_GET, redirigirPortal);
  servidorLocal.on("/gen_204", HTTP_GET, redirigirPortal);
  servidorLocal.on("/hotspot-detect.html", HTTP_GET, redirigirPortal);
  servidorLocal.on("/connecttest.txt", HTTP_GET, redirigirPortal);
  servidorLocal.on("/ncsi.txt", HTTP_GET, redirigirPortal);
  servidorLocal.on("/fwlink", HTTP_GET, redirigirPortal);

  servidorLocal.onNotFound([]() {
    if (servidorLocal.method() == HTTP_OPTIONS) {
      responderJson(200, "{}");
      return;
    }
    String ruta = servidorLocal.uri();
    if (ruta.startsWith("/api/")) {
      responderErrorJson(404, "Ruta de API no encontrada: " + ruta);
      return;
    }
    // Redirige cualquier direccion desconocida a la pantalla de acceso (portal
    // cautivo)
    redirigirA("/login.php");
  });
}
