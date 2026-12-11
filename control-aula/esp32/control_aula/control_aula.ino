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
#include <ir_Coolix.h>
#include <WebServer.h>
#include <WiFi.h>

// -----------------------------------------------------------------------------
// INSTANCIAS DE SERVICIOS DE RED Y PERIFERICOS INFRARROJOS
// -----------------------------------------------------------------------------
WebServer servidorLocal(PUERTO_LOCAL_HTTP);
DNSServer dnsPortal;
IRsend emisorIR(PIN_EMISOR_IR);
IRCoolixAC aireCoolix(PIN_EMISOR_IR);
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

// Temporizador no bloqueante para el segundo pulso de confirmacion de apagado IR
bool segundoPulsoEpsonPendiente = false;
unsigned long momentoSegundoPulsoEpsonMs = 0;
String segundoPulsoProto = "EPSON_NEC";
uint64_t segundoPulsoCodigo = CODIGO_PROYECTOR_APAGAR_DEF;
int segundoPulsoBits = 32;
uint64_t segundoPulsoPreambulo = CODIGO_PROYECTOR_PREAMBULO_DEF;

// Control de frecuencia para horarios automaticos y vigilancia del Punto de Acceso
unsigned long ultimaRevisionHorariosMs = 0;
unsigned long ultimaVigilanciaApMs = 0;

// -----------------------------------------------------------------------------
// DECLARACIONES PREVIAS DE FUNCIONES
// -----------------------------------------------------------------------------
void configurarServidorWeb();
void iniciarPuntoAccesoBlindado();
void iniciarRedWifiInteligente();
void vigilarWifiCliente();
void actualizarLedEstado();
void verificarHorariosAutomaticos();
void verificarCapturaIr();
void verificarComandosSerie();
void verificarSegundoPulsoEpson();
void emitirRafagaDiagnostico();
void probarBucleIr();
void aplicarHardwareLuces(int aulaId, int nuevoEstado);
void enviarCodigoIrUniversal(const String &protocolo, uint64_t codigo, int bits,
                             uint64_t preambulo = 0);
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
  enviarCodigoIrUniversal("EPSON_NEC", codigo, 32,
                          CODIGO_PROYECTOR_PREAMBULO_DEF);
}

// Emisor infrarrojo multimarca compatible con los protocolos de aula mas usados
void enviarCodigoIrUniversal(const String &protocolo, uint64_t codigo, int bits,
                             uint64_t preambulo) {
  String proto = protocolo;
  proto.trim();
  proto.toUpperCase();
  if (bits <= 0)
    bits = 32;

  receptorIR.disableIRIn();
  delay(8);

  if (proto == "EPSON_NEC") {
    uint64_t pre = (preambulo != 0) ? preambulo : CODIGO_PROYECTOR_PREAMBULO_DEF;
    if ((codigo & 0xFFFF0000ULL) == 0xC1AA0000ULL || preambulo != 0) {
      emisorIR.sendNEC(pre, 32);
      delay(28);
    }
    emisorIR.sendNEC(codigo, bits);
  } else if (proto == "COOLIX") {
    emisorIR.sendCOOLIX(codigo, (bits > 0 ? bits : 24), 2);
  } else if (proto == "SAMSUNG") {
    emisorIR.sendSAMSUNG(codigo, bits, 1);
  } else if (proto == "LG") {
    emisorIR.sendLG(codigo, bits, 1);
  } else if (proto == "SONY") {
    emisorIR.sendSony(codigo, (bits > 0 ? bits : 20), 2);
  } else if (proto == "PANASONIC") {
    emisorIR.sendPanasonic64(codigo, (bits > 0 ? bits : 48));
  } else if (proto == "MIDEA") {
    emisorIR.sendMidea(codigo, (bits > 0 ? bits : 48), 1);
  } else if (proto == "JVC") {
    emisorIR.sendJVC(codigo, (bits > 0 ? bits : 16), 1);
  } else if (proto == "SHARP") {
    emisorIR.sendSharpRaw(codigo, (bits > 0 ? bits : 15), 1);
  } else if (proto == "RC5") {
    emisorIR.sendRC5(codigo, (bits > 0 ? bits : 12));
  } else if (proto == "RC6") {
    emisorIR.sendRC6(codigo, (bits > 0 ? bits : 20));
  } else {
    if (preambulo != 0) {
      emisorIR.sendNEC(preambulo, 32);
      delay(28);
    }
    emisorIR.sendNEC(codigo, bits);
  }

  delay(12);
  receptorIR.enableIRIn();
}

// Emite la senal infrarroja segun el perfil de marca asignado al aula
void emitirIrDispositivo(int aulaId, const String &dispositivo,
                         const String &accion) {
  if (aulaId != ID_AULA_LOCAL)
    return;

  int indiceAula = buscarIndiceAula(aulaId);
  if (indiceAula < 0)
    return;
  RegistroAula &aula = bdAulas[indiceAula];

  String disp = aMinusculasRecortado(dispositivo);
  String acc = aMinusculasRecortado(accion);

  if (disp == "aire") {
    int idxPerfil = buscarIndicePerfilIr(aula.perfilAireId);
    RegistroPerfilIr perfilDefecto;
    perfilDefecto.nombre = "BGH / Star";
    perfilDefecto.protocolo = "COOLIX";
    perfilDefecto.bits = 24;
    perfilDefecto.nativoCoolix = true;
    perfilDefecto.hexPrender = "0xB23F40";
    perfilDefecto.hexApagar = "0xB27BE0";
    RegistroPerfilIr &p =
        (idxPerfil >= 0) ? bdPerfilesIr[idxPerfil] : perfilDefecto;

    // Si es un equipo Coolix nativo (BGH / Star / Surrey / Midea), sintetiza
    // temperatura real (17..30 C), modo y velocidad de ventilador
    if (p.nativoCoolix && p.protocolo.equalsIgnoreCase("COOLIX")) {
      if (acc == "apagar" || aula.aireEncendido == 0) {
        uint64_t codOff = CODIGO_AIRE_APAGAR_DEF;
        parsearCodigoHexIr(p.hexApagar, codOff);
        Serial.printf("[IR GPIO %d] Aire %s OFF -> 0x%06llX\n", PIN_EMISOR_IR,
                      p.nombre.c_str(), (unsigned long long)codOff);
        enviarCodigoIrUniversal("COOLIX", codOff, 24);
      } else {
        aireCoolix.on();
        String modo = aMinusculasRecortado(aula.aireModo);
        uint8_t modoCoolix = kCoolixCool;
        if (modo == "calor") modoCoolix = kCoolixHeat;
        else if (modo == "ventilar" || modo == "ventilacion") modoCoolix = kCoolixFan;
        else if (modo == "seco" || modo == "deshumidificar") modoCoolix = kCoolixDry;
        else if (modo == "auto") modoCoolix = kCoolixAuto;
        aireCoolix.setMode(modoCoolix);

        if (modoCoolix != kCoolixFan) {
          aireCoolix.setTemp(constrain(aula.aireTemp, 17, 30));
        }

        String fan = aMinusculasRecortado(aula.aireVentilador);
        uint8_t fanCoolix = kCoolixFanAuto;
        if (fan == "bajo" || fan == "min") fanCoolix = kCoolixFanMin;
        else if (fan == "medio" || fan == "med") fanCoolix = kCoolixFanMed;
        else if (fan == "alto" || fan == "max") fanCoolix = kCoolixFanMax;
        aireCoolix.setFan(fanCoolix, false);

        uint32_t trama = aireCoolix.getRaw();
        Serial.printf("[IR GPIO %d] Aire %s (%dC, %s, %s) -> 0x%06lX\n",
                      PIN_EMISOR_IR, p.nombre.c_str(), aula.aireTemp,
                      aula.aireModo.c_str(), aula.aireVentilador.c_str(),
                      (unsigned long)trama);
        enviarCodigoIrUniversal("COOLIX", trama, 24);
      }
      return;
    }

    // Perfil personalizado de cualquier otra marca de aire acondicionado
    String hexElegido = p.hexPrender;
    if (acc == "apagar") hexElegido = p.hexApagar;
    else if (acc == "temp_mas" && p.hexExtra1.length() > 0) hexElegido = p.hexExtra1;
    else if (acc == "temp_menos" && p.hexExtra2.length() > 0) hexElegido = p.hexExtra2;
    else if (acc == "modo" && p.hexExtra3.length() > 0) hexElegido = p.hexExtra3;
    else if (acc == "fan" && p.hexExtra4.length() > 0) hexElegido = p.hexExtra4;
    else if (acc == "swing" && p.hexExtra5.length() > 0) hexElegido = p.hexExtra5;

    uint64_t codigo = 0;
    uint64_t preambulo = 0;
    parsearCodigoHexIr(p.hexPreambulo, preambulo);
    if (parsearCodigoHexIr(hexElegido, codigo)) {
      Serial.printf("[IR GPIO %d] Aire %s (%s) %s -> 0x%llX\n", PIN_EMISOR_IR,
                    p.nombre.c_str(), p.protocolo.c_str(), acc.c_str(),
                    (unsigned long long)codigo);
      enviarCodigoIrUniversal(p.protocolo, codigo, p.bits, preambulo);
    }
    return;
  }

  if (disp == "proyector") {
    int idxPerfil = buscarIndicePerfilIr(aula.perfilProyId);
    RegistroPerfilIr perfilDefecto;
    perfilDefecto.id = 2;
    perfilDefecto.nombre = "Epson PowerLite";
    perfilDefecto.protocolo = "EPSON_NEC";
    perfilDefecto.bits = 32;
    perfilDefecto.doblePulsoApagar = true;
    perfilDefecto.hexPreambulo = "0x81C00FF0";
    perfilDefecto.hexPrender = "0xC1AA09F6";
    perfilDefecto.hexApagar = "0xC1AA09F6";
    perfilDefecto.hexExtra1 = "0xC1AA9B64";
    perfilDefecto.hexExtra2 = "0xC1AA0CF3";
    perfilDefecto.hexExtra3 = "0xC1AAA659";
    perfilDefecto.hexExtra4 = "0xC1AA49B6";
    perfilDefecto.hexExtra5 = "0xC1AAC936";
    perfilDefecto.hexVolMas = "0xC1AA19E6";
    perfilDefecto.hexVolMenos = "0xC1AA9966";
    RegistroPerfilIr &p =
        (idxPerfil >= 0) ? bdPerfilesIr[idxPerfil] : perfilDefecto;

    String hexElegido = "";
    uint32_t codigoAltEpson = 0;
    bool esApagar = false;

    if (acc == "prender" || acc == "encender") {
      hexElegido = p.hexPrender;
    } else if (acc == "apagar") {
      hexElegido = (p.hexApagar.length() > 0) ? p.hexApagar : p.hexPrender;
      esApagar = true;
    } else if (acc == "hdmi1") {
      hexElegido = p.hexExtra1;
    } else if (acc == "hdmi2") {
      hexElegido = p.hexExtra2;
    } else if (acc == "vga") {
      hexElegido = p.hexExtra3;
    } else if (acc == "freeze") {
      hexElegido = p.hexExtra4;
    } else if (acc == "av_mute" || acc == "vol_mute" || acc == "mute") {
      hexElegido = p.hexExtra5;
    } else if (acc == "vol_mas" || acc == "subir") {
      hexElegido = p.hexVolMas;
      if (p.protocolo.equalsIgnoreCase("EPSON_NEC"))
        codigoAltEpson = CODIGO_PROYECTOR_VOL_MAS_ALT;
    } else if (acc == "vol_menos" || acc == "bajar") {
      hexElegido = p.hexVolMenos;
      if (p.protocolo.equalsIgnoreCase("EPSON_NEC"))
        codigoAltEpson = CODIGO_PROYECTOR_VOL_MENOS_ALT;
    } else if (acc == "enter") {
      hexElegido = "0xC1AA0DF2";
    }

    uint64_t codigo = 0;
    uint64_t preambulo = 0;
    parsearCodigoHexIr(p.hexPreambulo, preambulo);
    if (parsearCodigoHexIr(hexElegido, codigo)) {
      Serial.printf("[IR GPIO %d] Proyector %s (%s) %s -> 0x%llX\n",
                    PIN_EMISOR_IR, p.nombre.c_str(), p.protocolo.c_str(),
                    acc.c_str(), (unsigned long long)codigo);
      enviarCodigoIrUniversal(p.protocolo, codigo, p.bits, preambulo);

      if (codigoAltEpson != 0) {
        delay(50);
        enviarCodigoIrUniversal("EPSON_NEC", codigoAltEpson, 32, preambulo);
      }

      if (esApagar && p.doblePulsoApagar) {
        segundoPulsoEpsonPendiente = true;
        momentoSegundoPulsoEpsonMs = millis() + PAUSA_PROYECTOR_APAGAR_MS;
        segundoPulsoProto = p.protocolo;
        segundoPulsoCodigo = codigo;
        segundoPulsoBits = p.bits;
        segundoPulsoPreambulo = preambulo;
        Serial.println(
            F("[IR PROYECTOR] Segundo pulso de apagado programado en 2000 ms"));
      }
    }
  }
}

// Dispara el segundo pulso de confirmacion de apagado tras 2000 ms sin bloquear HTTP
void verificarSegundoPulsoEpson() {
  if (!segundoPulsoEpsonPendiente)
    return;
  if ((long)(millis() - momentoSegundoPulsoEpsonMs) >= 0) {
    segundoPulsoEpsonPendiente = false;
    Serial.println(
        F("[IR PROYECTOR] Enviando segundo pulso de confirmacion de apagado..."));
    enviarCodigoIrUniversal(segundoPulsoProto, segundoPulsoCodigo,
                            segundoPulsoBits, segundoPulsoPreambulo);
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
  aireCoolix.begin();
  receptorIR.setUnknownThreshold(30);
  receptorIR.enableIRIn();

  // 3. Montar base de datos local en LittleFS y registrar proteccion IR
  cbAntesDeEscribirFlash = pausarIrAntesDeFlash;
  cbDespuesDeEscribirFlash = reanudarIrDespuesDeFlash;
  configurarZonaHorariaAR();
  iniciarBaseDeDatos();

  // 4. Iniciar red Wi-Fi inteligente: intenta una sola vez al arrancar conectarse
  //    a alguna red conocida de config.h (en el mismo canal del router) y luego
  //    mantiene ControlAula fijo sin volver a escanear en segundo plano
  iniciarRedWifiInteligente();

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

// Levanta el Punto de Acceso Wi-Fi en canal fijo sin ahorro de energia ni saltos
// de canal para garantizar conexion permanente con celulares Android e iOS
void iniciarPuntoAccesoBlindado() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(true, true);
  delay(60);

  WiFi.mode(WIFI_AP);
  WiFi.setSleep(false);

  IPAddress ipLocal(192, 168, 4, 1);
  IPAddress puertaEnlace(192, 168, 4, 1);
  IPAddress mascaraRed(255, 255, 255, 0);
  WiFi.softAPConfig(ipLocal, puertaEnlace, mascaraRed);
  WiFi.softAP(RED_AP_NOMBRE, RED_AP_CLAVE, CANAL_WIFI_AP, 0, MAX_CLIENTES_AP);
  delay(120);

  // Potencia de 17 dBm: cubre todo el aula evitando picos de corriente en 3.3V
  // que podrian reiniciar el radio RF en placas alimentadas por USB
  WiFi.setTxPower(WIFI_POWER_17dBm);

  IPAddress ipAp = WiFi.softAPIP();
  dnsPortal.stop();
  dnsPortal.start(53, "*", ipAp);

  Serial.println(
      F("------------------------------------------------------------"));
  Serial.printf("[RED AP ESTABLE] SSID: %s | Clave: %s | Canal: %d\n",
                RED_AP_NOMBRE, RED_AP_CLAVE, CANAL_WIFI_AP);
  Serial.print(F("[RED AP ESTABLE] Panel local: http://"));
  Serial.println(ipAp);
  Serial.println(
      F("------------------------------------------------------------"));
}

// Intento unico al arrancar: busca una sola vez las redes conocidas de config.h
// antes de que se conecten celulares. Si encuentra una (casa o escuela), se
// conecta y levanta ControlAula en el mismo canal del router; si no, queda en
// modo AP puro en canal fijo sin volver a escanear jamas en loop().
void iniciarRedWifiInteligente() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(true, true);
  delay(60);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_17dBm);

  Serial.println(F("[WIFI] Buscando redes conocidas (intento unico al arrancar)..."));
  int encontradas = WiFi.scanNetworks(false, false, false, 180);
  int mejorIdx = -1;
  int mejorRssi = -999;
  int canalRouter = CANAL_WIFI_AP;

  for (int i = 0; i < encontradas; i++) {
    String ssid = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    for (int j = 0; j < TOTAL_REDES_WIFI; j++) {
      if (ssid.equals(REDES_WIFI[j].nombre) && rssi > mejorRssi) {
        mejorRssi = rssi;
        mejorIdx = j;
        canalRouter = WiFi.channel(i);
      }
    }
  }
  WiFi.scanDelete();

  if (mejorIdx >= 0) {
    Serial.printf("[WIFI] Red conocida detectada: %s (Canal %d, RSSI %d dBm). Conectando...\n",
                  REDES_WIFI[mejorIdx].nombre, canalRouter, mejorRssi);
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(false);
    WiFi.begin(REDES_WIFI[mejorIdx].nombre, REDES_WIFI[mejorIdx].clave);

    unsigned long inicio = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - inicio < 5500)) {
      delay(150);
    }

    if (WiFi.status() == WL_CONNECTED) {
      int canalFinal = WiFi.channel();
      if (canalFinal < 1 || canalFinal > 13) canalFinal = canalRouter;

      IPAddress ipLocal(192, 168, 4, 1);
      IPAddress puertaEnlace(192, 168, 4, 1);
      IPAddress mascaraRed(255, 255, 255, 0);
      WiFi.softAPConfig(ipLocal, puertaEnlace, mascaraRed);
      WiFi.softAP(RED_AP_NOMBRE, RED_AP_CLAVE, canalFinal, 0, MAX_CLIENTES_AP);
      delay(120);
      WiFi.setTxPower(WIFI_POWER_17dBm);

      IPAddress ipAp = WiFi.softAPIP();
      dnsPortal.stop();
      dnsPortal.start(53, "*", ipAp);

      configTime(DESFASE_GMT_SEG, DESFASE_VERANO_SEG, "pool.ntp.org",
                 "time.nist.gov");
      ntpIniciado = true;

      Serial.println(F("------------------------------------------------------------"));
      Serial.printf("[RED DUAL ESTABLE] Router: %s | IP PC/Red: http://%s\n",
                    REDES_WIFI[mejorIdx].nombre, WiFi.localIP().toString().c_str());
      Serial.printf("[RED DUAL ESTABLE] AP propio: %s (Clave: %s) | Canal %d | http://%s\n",
                    RED_AP_NOMBRE, RED_AP_CLAVE, canalFinal, ipAp.toString().c_str());
      Serial.println(F("------------------------------------------------------------"));
      return;
    }
    Serial.println(F("[WIFI] No se pudo completar la conexion al router. Usando modo AP puro."));
  } else {
    Serial.println(F("[WIFI] Sin redes conocidas cerca. Iniciando modo AP puro."));
  }

  iniciarPuntoAccesoBlindado();
}

// Perro guardian del Punto de Acceso: verifica que el AP permanezca siempre
// activo sin ejecutar escaneos STA de fondo que corten la senal a los celulares
void vigilarWifiCliente() {
  if (WiFi.status() == WL_CONNECTED && !ntpIniciado) {
    configTime(DESFASE_GMT_SEG, DESFASE_VERANO_SEG, "pool.ntp.org",
               "time.nist.gov");
    ntpIniciado = true;
  }

  unsigned long ahora = millis();
  if (ahora - ultimaVigilanciaApMs < 8000)
    return;
  ultimaVigilanciaApMs = ahora;

  IPAddress ipActual = WiFi.softAPIP();
  if ((WiFi.getMode() & WIFI_AP) == 0 || ipActual[0] != 192) {
    Serial.println(F("[WATCHDOG AP] Restaurando Punto de Acceso ControlAula..."));
    iniciarPuntoAccesoBlindado();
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
// Sincronizacion pasiva por escucha IR: si alguien usa el control remoto fisico
// del aire o proyector dentro del aula y el KY-022 (GPIO 15) recibe ese codigo,
// actualiza automaticamente el estado del salon local en memoria y en la web.
void sincronizarEstadoDesdeIrFisico(const String &valorHex) {
  auto leerHex = [](const String &s) -> uint64_t {
    uint64_t v = 0;
    return parsearCodigoHexIr(s, v) ? v : 0;
  };
  uint64_t codigoRecibido = leerHex(valorHex);
  if (codigoRecibido == 0)
    return;

  int idxAula = buscarIndiceAula(ID_AULA_LOCAL);
  if (idxAula < 0)
    return;
  RegistroAula &aula = bdAulas[idxAula];
  bool cambio = false;
  String detalleSync = "";

  // 1. Verificar coincidencia con la marca de Aire Acondicionado asignada
  int idxAire = buscarIndicePerfilIr(aula.perfilAireId);
  if (idxAire >= 0) {
    const RegistroPerfilIr &pAire = bdPerfilesIr[idxAire];
    uint64_t codOn = leerHex(pAire.hexPrender);
    uint64_t codOff = leerHex(pAire.hexApagar);
    if (codOn > 0 && codOn == codOff && codigoRecibido == codOn) {
      aula.aireEncendido = aula.aireEncendido ? 0 : 1;
      cambio = true;
      detalleSync = aula.aireEncendido ? "Aire encendido (control fisico)" : "Aire apagado (control fisico)";
    } else if (codOn > 0 && codigoRecibido == codOn) {
      aula.aireEncendido = 1;
      cambio = true;
      detalleSync = "Aire encendido (control fisico)";
    } else if (codOff > 0 && codigoRecibido == codOff) {
      aula.aireEncendido = 0;
      cambio = true;
      detalleSync = "Aire apagado (control fisico)";
    }
  }

  // 2. Verificar coincidencia con la marca de Proyector asignada
  int idxProy = buscarIndicePerfilIr(aula.perfilProyId);
  if (!cambio && idxProy >= 0) {
    const RegistroPerfilIr &pProy = bdPerfilesIr[idxProy];
    uint64_t codOn = leerHex(pProy.hexPrender);
    uint64_t codOff = leerHex(pProy.hexApagar);
    uint64_t codH1 = leerHex(pProy.hexExtra1);
    uint64_t codH2 = leerHex(pProy.hexExtra2);
    uint64_t codVga = leerHex(pProy.hexExtra3);
    uint64_t codFreeze = leerHex(pProy.hexExtra4);
    uint64_t codMute = leerHex(pProy.hexExtra5);

    if (codOn > 0 && codOn == codOff && codigoRecibido == codOn) {
      aula.proyEncendido = aula.proyEncendido ? 0 : 1;
      if (!aula.proyEncendido) {
        aula.proyCongelado = 0;
        aula.proySilencio = 0;
      }
      cambio = true;
      detalleSync = aula.proyEncendido ? "Proyector encendido (control fisico)" : "Proyector apagado (control fisico)";
    } else if (codOn > 0 && codigoRecibido == codOn) {
      aula.proyEncendido = 1;
      cambio = true;
      detalleSync = "Proyector encendido (control fisico)";
    } else if (codOff > 0 && codigoRecibido == codOff) {
      aula.proyEncendido = 0;
      aula.proyCongelado = 0;
      aula.proySilencio = 0;
      cambio = true;
      detalleSync = "Proyector apagado (control fisico)";
    } else if (codH1 > 0 && codigoRecibido == codH1) {
      aula.proyEncendido = 1;
      aula.proyFuente = "hdmi1";
      cambio = true;
      detalleSync = "Proyector en HDMI 1 (control fisico)";
    } else if (codH2 > 0 && codigoRecibido == codH2) {
      aula.proyEncendido = 1;
      aula.proyFuente = "hdmi2";
      cambio = true;
      detalleSync = "Proyector en HDMI 2 (control fisico)";
    } else if (codVga > 0 && codigoRecibido == codVga) {
      aula.proyEncendido = 1;
      aula.proyFuente = "vga";
      cambio = true;
      detalleSync = "Proyector en VGA (control fisico)";
    } else if (codFreeze > 0 && codigoRecibido == codFreeze) {
      aula.proyCongelado = aula.proyCongelado ? 0 : 1;
      cambio = true;
      detalleSync = "Proyector congelar alternado (control fisico)";
    } else if (codMute > 0 && codigoRecibido == codMute) {
      aula.proySilencio = aula.proySilencio ? 0 : 1;
      cambio = true;
      detalleSync = "Proyector pantalla negra alternada (control fisico)";
    }
  }

  if (cambio) {
    registrarEventoLocal("ir_fisico", "SYNC_IR_FISICO", detalleSync, aula.id);
    guardarBaseDeDatos();
    Serial.printf("[SYNC KY-022] Estado actualizado automaticamente: %s\n", detalleSync.c_str());
  }
}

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
  sincronizarEstadoDesdeIrFisico(valorHex);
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
    sincronizarHardwareAula(aula);
    hardware["perfil_aire_id"] = aula.perfilAireId;
    hardware["perfil_proyector_id"] = aula.perfilProyId;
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
    sincronizarHardwareAula(aula);
    String accion = aMinusculasRecortado(cuerpo["accion"] | "");
    if (accion == "apagar") {
      aula.aireEncendido = 0;
    } else if (accion == "prender" || accion == "encender") {
      aula.aireEncendido = 1;
    } else if (accion == "temp_mas") {
      aula.aireEncendido = 1;
      aula.aireTemp = constrain(aula.aireTemp + 1, 17, 30);
    } else if (accion == "temp_menos") {
      aula.aireEncendido = 1;
      aula.aireTemp = constrain(aula.aireTemp - 1, 17, 30);
    } else if (!cuerpo["encendido"].isNull()) {
      aula.aireEncendido = (cuerpo["encendido"].as<int>() == 1) ? 1 : 0;
    } else {
      aula.aireEncendido = 1;
    }

    if (!cuerpo["temp"].isNull())
      aula.aireTemp = constrain(cuerpo["temp"].as<int>(), 17, 30);
    if (!cuerpo["modo"].isNull())
      aula.aireModo = cuerpo["modo"].as<String>();
    if (!cuerpo["fan"].isNull())
      aula.aireVentilador = cuerpo["fan"].as<String>();
    if (!cuerpo["swing"].isNull())
      aula.aireOscilacion = cuerpo["swing"].as<int>() ? 1 : 0;

    String accionIr = (aula.aireEncendido == 0)
                          ? "apagar"
                          : ((accion == "temp_mas" || accion == "temp_menos" ||
                              accion == "modo" || accion == "fan" ||
                              accion == "swing")
                                 ? accion
                                 : "prender");
    emitirIrDispositivo(aulaId, "aire", accionIr);

    String resumen =
        (aula.aireEncendido == 0)
            ? ("Aire APAGADO (" + aula.nombre + ")")
            : ("Aire " + String(aula.aireTemp) + "°C " + aula.aireModo + " (" +
               aula.nombre + ")");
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
    res["marca_aire"] = aula.marcaAire;
    res["protocolo_aire"] = aula.protoAire;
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
      sincronizarHardwareAula(aula);
      hardware["perfil_aire_id"] = aula.perfilAireId;
      hardware["perfil_proyector_id"] = aula.perfilProyId;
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
      if ((cuerpo["perfil_aire_id"] | 0) > 0)
        aula.perfilAireId = cuerpo["perfil_aire_id"].as<int>();
      if ((cuerpo["perfil_proyector_id"] | 0) > 0)
        aula.perfilProyId = cuerpo["perfil_proyector_id"].as<int>();
      sincronizarHardwareAula(aula);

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
      if ((cuerpo["perfil_aire_id"] | 0) > 0)
        bdAulas[indiceAula].perfilAireId = cuerpo["perfil_aire_id"].as<int>();
      if ((cuerpo["perfil_proyector_id"] | 0) > 0)
        bdAulas[indiceAula].perfilProyId =
            cuerpo["perfil_proyector_id"].as<int>();
      sincronizarHardwareAula(bdAulas[indiceAula]);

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
  // 16B. API PERFILES Y CODIGOS INFRARROJOS (GET y POST /api/perfiles_ir.php)
  //      Permite agregar nuevas marcas de aires/proyectores, clonar botones
  //      desde el sensor KY-022 y probar codigos en vivo sobre GPIO 18.
  // =========================================================================
  servidorLocal.on("/api/perfiles_ir.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(doc, 12288);
    doc["ok"] = true;
    JsonArray arrPerfiles = CA_DEFINIR_ARR(doc, "perfiles");
    for (int i = 0; i < bdTotalPerfilesIr; i++) {
      RegistroPerfilIr &p = bdPerfilesIr[i];
      JsonObject obj = CA_AGREGAR_OBJ(arrPerfiles);
      obj["id"] = p.id;
      obj["nombre"] = p.nombre;
      obj["categoria"] = p.categoria;
      obj["protocolo"] = p.protocolo;
      obj["bits"] = p.bits;
      obj["nativo_coolix"] = p.nativoCoolix ? 1 : 0;
      obj["doble_pulso"] = p.doblePulsoApagar ? 1 : 0;
      obj["hex_preambulo"] = p.hexPreambulo;
      obj["hex_prender"] = p.hexPrender;
      obj["hex_apagar"] = p.hexApagar;
      obj["hex_extra1"] = p.hexExtra1;
      obj["hex_extra2"] = p.hexExtra2;
      obj["hex_extra3"] = p.hexExtra3;
      obj["hex_extra4"] = p.hexExtra4;
      obj["hex_extra5"] = p.hexExtra5;
      obj["hex_vol_mas"] = p.hexVolMas;
      obj["hex_vol_menos"] = p.hexVolMenos;
    }

    JsonArray arrCapturas = CA_DEFINIR_ARR(doc, "capturas");
    for (int i = bdTotalCapturas - 1; i >= 0; i--) {
      JsonObject obj = CA_AGREGAR_OBJ(arrCapturas);
      obj["id"] = bdCapturas[i].id;
      obj["protocolo"] = bdCapturas[i].protocolo;
      obj["valor"] = bdCapturas[i].valor;
      obj["bits"] = bdCapturas[i].bits;
      obj["creado_en"] = bdCapturas[i].creadoEn;
    }

    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/perfiles_ir.php", HTTP_POST, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(cuerpo, 2048);
    if (!analizarCuerpoJson(cuerpo)) {
      responderErrorJson(400, "JSON invalido");
      return;
    }
    if (!validarTokenCsrf(ses, cuerpo.as<JsonObjectConst>()))
      return;

    String op = aMinusculasRecortado(cuerpo["operacion"] | "");

    if (op == "probar_codigo") {
      String proto = cuerpo["protocolo"] | "NEC";
      String hex = cuerpo["codigo_hex"] | "";
      String preHex = cuerpo["preambulo_hex"] | "";
      int bits = cuerpo["bits"] | 32;
      uint64_t valor = 0;
      uint64_t pre = 0;
      parsearCodigoHexIr(preHex, pre);
      if (!parsearCodigoHexIr(hex, valor)) {
        responderErrorJson(422, "Ingrese un codigo hexadecimal valido (ej. 0xC1AA09F6)");
        return;
      }
      enviarCodigoIrUniversal(proto, valor, bits, pre);
      responderExitoMensaje("Señal infrarroja emitida (" + proto + " · " + hex + ")");
      return;
    }

    if (op == "limpiar_capturas") {
      bdTotalCapturas = 0;
      responderExitoMensaje("Historial de capturas limpiado");
      return;
    }

    if (op == "asignar_aula") {
      int aulaId = cuerpo["aula_id"] | 0;
      int idxAula = buscarIndiceAula(aulaId);
      if (idxAula < 0) {
        responderErrorJson(404, "Aula no encontrada");
        return;
      }
      if ((cuerpo["perfil_aire_id"] | 0) > 0)
        bdAulas[idxAula].perfilAireId = cuerpo["perfil_aire_id"].as<int>();
      if ((cuerpo["perfil_proyector_id"] | 0) > 0)
        bdAulas[idxAula].perfilProyId = cuerpo["perfil_proyector_id"].as<int>();
      sincronizarHardwareAula(bdAulas[idxAula]);
      guardarBaseDeDatos();
      registrarEventoLocal("panel", "PERFIL_IR_AULA",
                           "Perfiles IR actualizados en '" +
                               bdAulas[idxAula].nombre + "'",
                           aulaId);
      responderExitoMensaje("Equipos infrarrojos asignados a " +
                            bdAulas[idxAula].nombre);
      return;
    }

    if (op == "crear" || op == "editar") {
      int id = cuerpo["id"] | 0;
      String nombre = cuerpo["nombre"] | "";
      nombre.trim();
      String categoria = aMinusculasRecortado(cuerpo["categoria"] | "aire");
      String protocolo = cuerpo["protocolo"] | "NEC";
      protocolo.trim();
      protocolo.toUpperCase();
      int bits = constrain(cuerpo["bits"] | 32, 8, 64);

      if (nombre.length() < 2) {
        responderErrorJson(422, "Indique la marca o nombre del equipo");
        return;
      }
      if (categoria != "aire" && categoria != "proyector") {
        responderErrorJson(422, "Categoria invalida");
        return;
      }

      int idx = -1;
      if (op == "editar" && id > 0) {
        idx = buscarIndicePerfilIr(id);
        if (idx < 0) {
          responderErrorJson(404, "Perfil IR no encontrado");
          return;
        }
      } else {
        if (bdTotalPerfilesIr >= MAX_PERFILES_IR) {
          responderErrorJson(422, "Limite maximo de 16 perfiles IR alcanzado");
          return;
        }
        idx = bdTotalPerfilesIr++;
        bdPerfilesIr[idx] = RegistroPerfilIr();
        bdPerfilesIr[idx].id = bdSigPerfilIrId++;
      }

      RegistroPerfilIr &p = bdPerfilesIr[idx];
      p.nombre = nombre;
      p.categoria = categoria;
      p.protocolo = protocolo;
      p.bits = bits;
      p.nativoCoolix = (cuerpo["nativo_coolix"] | 0) == 1;
      p.doblePulsoApagar = (cuerpo["doble_pulso"] | 0) == 1;
      p.hexPreambulo = cuerpo["hex_preambulo"] | "";
      p.hexPrender = cuerpo["hex_prender"] | "";
      p.hexApagar = cuerpo["hex_apagar"] | "";
      p.hexExtra1 = cuerpo["hex_extra1"] | "";
      p.hexExtra2 = cuerpo["hex_extra2"] | "";
      p.hexExtra3 = cuerpo["hex_extra3"] | "";
      p.hexExtra4 = cuerpo["hex_extra4"] | "";
      p.hexExtra5 = cuerpo["hex_extra5"] | "";
      p.hexVolMas = cuerpo["hex_vol_mas"] | "";
      p.hexVolMenos = cuerpo["hex_vol_menos"] | "";

      for (int k = 0; k < bdTotalAulas; k++) {
        sincronizarHardwareAula(bdAulas[k]);
      }
      guardarBaseDeDatos();
      registrarEventoLocal("panel", "GUARDAR_PERFIL_IR",
                           "Perfil IR '" + p.nombre + "' (" + p.protocolo +
                               ") guardado por " +
                               bdUsuarios[indiceUsr].usuario,
                           0);
      responderExitoMensaje("Perfil infrarrojo '" + p.nombre + "' guardado");
      return;
    }

    if (op == "eliminar") {
      int id = cuerpo["id"] | 0;
      if (id == 1 || id == 2) {
        responderErrorJson(422, "Los perfiles base de fabrica (#1 y #2) estan protegidos");
        return;
      }
      int idx = buscarIndicePerfilIr(id);
      if (idx < 0) {
        responderErrorJson(404, "Perfil IR no encontrado");
        return;
      }
      String nombreBorrado = bdPerfilesIr[idx].nombre;
      for (int i = idx; i < bdTotalPerfilesIr - 1; i++) {
        bdPerfilesIr[i] = bdPerfilesIr[i + 1];
      }
      bdTotalPerfilesIr--;

      for (int k = 0; k < bdTotalAulas; k++) {
        if (bdAulas[k].perfilAireId == id) bdAulas[k].perfilAireId = 1;
        if (bdAulas[k].perfilProyId == id) bdAulas[k].perfilProyId = 2;
        sincronizarHardwareAula(bdAulas[k]);
      }
      guardarBaseDeDatos();
      registrarEventoLocal("panel", "ELIMINAR_PERFIL_IR",
                           "Perfil IR '" + nombreBorrado + "' eliminado", 0);
      responderExitoMensaje("Perfil '" + nombreBorrado + "' eliminado");
      return;
    }

    responderErrorJson(400, "Operacion no reconocida");
  });

  // =========================================================================
  // 16C. API ESTADO Y CONEXION WI-FI BAJO DEMANDA (GET/POST /api/red_wifi.php)
  // =========================================================================
  servidorLocal.on("/api/red_wifi.php", HTTP_GET, []() {
    RegistroSesion *ses = nullptr;
    int indiceUsr = -1;
    if (!requerirAutenticacionApi(ses, indiceUsr, true))
      return;

    CA_DOC_JSON(doc, 512);
    doc["ok"] = true;
    doc["ap_ssid"] = RED_AP_NOMBRE;
    doc["ap_ip"] = WiFi.softAPIP().toString();
    doc["ap_canal"] = CANAL_WIFI_AP;
    doc["ap_clientes"] = WiFi.softAPgetStationNum();
    doc["sta_conectado"] = (WiFi.status() == WL_CONNECTED) ? 1 : 0;
    doc["sta_ssid"] = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : "";
    doc["sta_ip"] =
        (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "";
    doc["heap_libre"] = ESP.getFreeHeap();
    doc["uptime_seg"] = (unsigned long)(millis() / 1000);
    String salida;
    serializeJson(doc, salida);
    responderJson(200, salida);
  });

  servidorLocal.on("/api/red_wifi.php", HTTP_POST, []() {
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

    String op = aMinusculasRecortado(cuerpo["operacion"] | "");
    if (op == "solo_ap") {
      iniciarPuntoAccesoBlindado();
      responderExitoMensaje("Modo Punto de Acceso exclusivo restablecido en canal " + String(CANAL_WIFI_AP));
      return;
    }
    if (op == "conectar_sta") {
      String ssid = cuerpo["ssid"] | "";
      String clave = cuerpo["clave"] | "";
      ssid.trim();
      if (ssid.length() == 0) {
        responderErrorJson(422, "Indique el nombre de la red Wi-Fi");
        return;
      }
      WiFi.mode(WIFI_AP_STA);
      WiFi.setSleep(false);
      WiFi.begin(ssid.c_str(), clave.c_str());
      unsigned long inicio = millis();
      while (WiFi.status() != WL_CONNECTED && (millis() - inicio < 5500)) {
        delay(150);
      }
      if (WiFi.status() == WL_CONNECTED) {
        configTime(DESFASE_GMT_SEG, DESFASE_VERANO_SEG, "pool.ntp.org",
                   "time.nist.gov");
        ntpIniciado = true;
        responderExitoMensaje("Conectado a '" + ssid + "' (IP: " +
                              WiFi.localIP().toString() + ")");
      } else {
        iniciarPuntoAccesoBlindado();
        responderErrorJson(422, "No se pudo conectar a '" + ssid +
                                    "'. Se mantuvo la red ControlAula estable.");
      }
      return;
    }
    responderErrorJson(400, "Operacion Wi-Fi invalida");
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
  // 18. VERIFICACION DE CONECTIVIDAD WI-FI (ANDROID, iOS, WINDOWS)
  //     Responde 204 / Success a las sondas del sistema operativo para evitar
  //     que Android o Motorola desconecten automaticamente el Wi-Fi local por
  //     "falta de Internet" o desvien el trafico hacia datos moviles 4G.
  // =========================================================================
  servidorLocal.on("/generate_204", HTTP_GET, []() {
    servidorLocal.send(204, "text/plain", "");
  });
  servidorLocal.on("/gen_204", HTTP_GET, []() {
    servidorLocal.send(204, "text/plain", "");
  });
  servidorLocal.on("/hotspot-detect.html", HTTP_GET, []() {
    servidorLocal.send(200, "text/html",
                       "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
  });
  servidorLocal.on("/connecttest.txt", HTTP_GET, []() {
    servidorLocal.send(200, "text/plain", "Microsoft Connect Test");
  });
  servidorLocal.on("/ncsi.txt", HTTP_GET, []() {
    servidorLocal.send(200, "text/plain", "Microsoft NCSI");
  });
  servidorLocal.on("/fwlink", HTTP_GET, []() {
    redirigirA("http://" + WiFi.softAPIP().toString() + "/login.php");
  });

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
