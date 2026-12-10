#ifndef STORAGE_DB_H
#define STORAGE_DB_H

// =============================================================================
// PROYECTO: Control de Aula - MODO 100% AUTONOMO EN ESP32
// ARCHIVO: storage_db.h
// Descripcion:
//   Motor de base de datos local almacenado en la memoria Flash interna del
//   ESP32 mediante el sistema de archivos LittleFS (archivo /db.json).
//   Mantiene una copia rapida en memoria RAM para responder al instante las
//   peticiones web y escribe en Flash cada vez que cambian aulas, tipos,
//   horarios, usuarios o preferencias, por lo que los datos NO se borran al
//   desconectar la alimentacion electrica del ESP32.
// =============================================================================

#include "config.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <limits.h>
#include <mbedtls/md.h>
#include <sys/time.h>
#include <time.h>

// Macros de compatibilidad transparente entre ArduinoJson version 6 y version 7
#if ARDUINOJSON_VERSION_MAJOR >= 7
#define CA_DOC_JSON(nombre, capacidad) JsonDocument nombre
#define CA_AGREGAR_OBJ(arreglo) ((arreglo).add<JsonObject>())
#define CA_DEFINIR_OBJ(objeto, clave) ((objeto)[clave].to<JsonObject>())
#define CA_DEFINIR_ARR(objeto, clave) ((objeto)[clave].to<JsonArray>())
#else
#define CA_DOC_JSON(nombre, capacidad) DynamicJsonDocument nombre(capacidad)
#define CA_AGREGAR_OBJ(arreglo) ((arreglo).createNestedObject())
#define CA_DEFINIR_OBJ(objeto, clave) ((objeto).createNestedObject(clave))
#define CA_DEFINIR_ARR(objeto, clave) ((objeto).createNestedArray(clave))
#endif

// Limites maximos de registros para cuidar el uso de memoria RAM y Flash del
// ESP32
#define MAX_AULAS 12
#define MAX_TIPOS 16
#define MAX_HORARIOS 16
#define MAX_USUARIOS 20
#define MAX_PERFILES_IR 16
#define MAX_REGISTROS 60
#define MAX_REGISTROS_FLASH 30
#define MAX_CAPTURAS 16
#define MAX_SESIONES 12

// Ruta del archivo de base de datos dentro de la particion LittleFS
#define RUTA_ARCHIVO_DB "/db.json"

// -----------------------------------------------------------------------------
// ESTRUCTURAS DE DATOS EN MEMORIA RAM
// -----------------------------------------------------------------------------

// Representa un perfil de codigos infrarrojos de una marca de aire o proyector
struct RegistroPerfilIr {
  int id = 0;
  String nombre;            // Ej. "BGH / Star (Coolix)", "Samsung Split", "Epson PowerLite"
  String categoria;         // "aire" o "proyector"
  String protocolo;         // "COOLIX", "EPSON_NEC", "NEC", "SAMSUNG", "LG", "SONY", "PANASONIC", "MIDEA", "JVC", "RC5", "RC6"
  int bits = 32;            // Longitud de trama en bits (ej. 24 o 32)
  bool nativoCoolix = false;// Sintetiza temperatura/modo/ventilador real con IRCoolixAC
  bool doblePulsoApagar = false; // Envia confirmacion de apagado a los 2000 ms (ej. proyectores)
  String hexPreambulo = ""; // Preambulo opcional previo (ej. 0x81C00FF0 en Epson)
  String hexPrender = "";   // Comando encender
  String hexApagar = "";    // Comando apagar
  String hexExtra1 = "";    // Aire: Temp +    | Proyector: HDMI 1
  String hexExtra2 = "";    // Aire: Temp -    | Proyector: HDMI 2
  String hexExtra3 = "";    // Aire: Modo      | Proyector: VGA
  String hexExtra4 = "";    // Aire: Ventilador| Proyector: Congelar imagen
  String hexExtra5 = "";    // Aire: Oscilacion| Proyector: Pantalla en negro
  String hexVolMas = "";    // Proyector: Subir volumen
  String hexVolMenos = "";  // Proyector: Bajar volumen
};

// Representa un aula, laboratorio, taller o espacio fisico administrado
struct RegistroAula {
  int id = 0;
  String nombre;
  String tipo = "Aula";
  String ubicacion = "";
  bool activa = true;
  int perfilAireId = 1;
  int perfilProyId = 2;
  String marcaAire = "BGH / Star";
  String protoAire = "COOLIX";
  String marcaProy = "Epson";
  String protoProy = "EPSON_NEC";
  int luces = 0;
  int aireEncendido = 0;
  int aireTemp = 24;
  String aireModo = "frio";
  String aireVentilador = "auto";
  int aireOscilacion = 0;
  int proyEncendido = 0;
  String proyFuente = "hdmi1";
  int proyCongelado = 0;
  int proySilencio = 0;
  int proyVolumen = 50;
};

// Representa una categoria de espacio fisico (ej. Aula, Laboratorio, SUM)
struct RegistroTipo {
  int id = 0;
  String nombre;
  String icono = "ico-puerta";
};

// Representa una regla de apagado automatico programado por hora y dias
struct RegistroHorario {
  int id = 0;
  String nombre;
  String hora = "18:30";
  String dias = "1,2,3,4,5";
  String accion = "todo";
  bool activo = true;
  String ultimaEjecucion =
      ""; // Formato AAAA-MM-DD para no repetir el mismo dia
};

// Representa una cuenta de acceso (administrador o cuenta de aula)
struct RegistroUsuario {
  int id = 0;
  int aulaId = 0; // 0 indica administrador sin aula fija
  String usuario;
  String claveHash; // Resumen criptografico SHA-256 con sal
  String nombreCompleto;
  String rol = "aula"; // "admin" o "aula"
  bool activo = true;
  String preferenciasJson = "";
};

// Representa una entrada del historial de eventos de auditoria
struct RegistroEvento {
  int id = 0;
  int aulaId = 0;
  String origen;
  String evento;
  String detalle;
  String creadoEn;
};

// Representa una trama infrarroja capturada por el sensor receptor KY-022
struct RegistroCaptura {
  int id = 0;
  int aulaId = ID_AULA_LOCAL;
  String protocolo;
  String valor;
  int bits = 0;
  String creadoEn;
};

// Representa una sesion web activa autenticada mediante cookie CA_SID
struct RegistroSesion {
  bool activa = false;
  String idSesion;
  String tokenCsrf;
  int usuarioId = 0;
  unsigned long ultimoUsoMs = 0;
};

// -----------------------------------------------------------------------------
// TABLAS GLOBALES EN MEMORIA RAM Y CONTADORES AUTOINCREMENTALES
// -----------------------------------------------------------------------------
static RegistroAula bdAulas[MAX_AULAS];
static int bdTotalAulas = 0;
static int bdSigAulaId = 4;

static RegistroTipo bdTipos[MAX_TIPOS];
static int bdTotalTipos = 0;
static int bdSigTipoId = 7;

static RegistroHorario bdHorarios[MAX_HORARIOS];
static int bdTotalHorarios = 0;
static int bdSigHorarioId = 1;

static RegistroUsuario bdUsuarios[MAX_USUARIOS];
static int bdTotalUsuarios = 0;
static int bdSigUsuarioId = 5;

static RegistroPerfilIr bdPerfilesIr[MAX_PERFILES_IR];
static int bdTotalPerfilesIr = 0;
static int bdSigPerfilIrId = 5;

static RegistroEvento bdEventos[MAX_REGISTROS];
static int bdTotalEventos = 0;
static int bdSigEventoId = 1;

static RegistroCaptura bdCapturas[MAX_CAPTURAS];
static int bdTotalCapturas = 0;
static int bdSigCapturaId = 1;

static RegistroSesion bdSesiones[MAX_SESIONES];

static bool bdLittleFsDisponible = false;
static bool bdHoraSincronizada = false;

// Funciones de aviso opcionales para pausar interrupciones IR al escribir en
// Flash
static void (*cbAntesDeEscribirFlash)() = nullptr;
static void (*cbDespuesDeEscribirFlash)() = nullptr;

// -----------------------------------------------------------------------------
// 1. UTILIDADES DE SEGURIDAD (SHA-256 Y TOKENS), TEXTO Y RELOJ LOCAL
// -----------------------------------------------------------------------------

// Calcula el hash SHA-256 con sal fija para almacenar contrasenas de forma
// segura
inline String calcularHashSha256(const String &textoPlano) {
  String textoConSal = "CA_ESP32_SALT_v3:" + textoPlano;
  uint8_t salida[32];
  mbedtls_md_context_t contexto;
  mbedtls_md_init(&contexto);
  mbedtls_md_setup(&contexto, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
  mbedtls_md_starts(&contexto);
  mbedtls_md_update(&contexto, (const unsigned char *)textoConSal.c_str(),
                    textoConSal.length());
  mbedtls_md_finish(&contexto, salida);
  mbedtls_md_free(&contexto);

  char hex[65];
  for (int i = 0; i < 32; i++) {
    sprintf(hex + i * 2, "%02x", salida[i]);
  }
  hex[64] = '\0';
  return String(hex);
}

// Genera una cadena hexadecimal aleatoria usando el generador por hardware del
// ESP32
inline String generarTokenHex(int cantidadBytes = 16) {
  String resultado;
  resultado.reserve(cantidadBytes * 2);
  char bloque[9];
  int generados = 0;
  while (generados < cantidadBytes) {
    uint32_t aleatorio = esp_random();
    sprintf(bloque, "%08lx", (unsigned long)aleatorio);
    int tomar = min(8, (cantidadBytes - generados) * 2);
    for (int i = 0; i < tomar; i++)
      resultado += bloque[i];
    generados += tomar / 2;
  }
  return resultado;
}

// Quita espacios y pasa a minusculas para comparar nombres de usuario sin
// errores
inline String normalizarCompacto(const String &texto) {
  String resultado;
  resultado.reserve(texto.length());
  for (unsigned int i = 0; i < texto.length(); i++) {
    char c = texto.charAt(i);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
      continue;
    resultado += (char)tolower((unsigned char)c);
  }
  return resultado;
}

// Recorta espacios en los extremos y convierte todo el texto a minusculas
inline String aMinusculasRecortado(const String &texto) {
  String copia = texto;
  copia.trim();
  copia.toLowerCase();
  return copia;
}

// Configura la zona horaria oficial de Argentina (ART = UTC-3)
inline void configurarZonaHorariaAR() {
  setenv("TZ", "ART3", 1);
  tzset();
}

// Ajusta el reloj interno del ESP32 cuando el navegador envia su marca de
// tiempo Unix
inline void sincronizarHoraDesdeUnix(long segundosEpoch) {
  if (segundosEpoch < 1700000000L)
    return;
  time_t ahora = time(nullptr);
  // Se actualiza si nunca se sincronizo o si la diferencia supera 60 segundos
  if (ahora < 1700000000L || labs((long)ahora - segundosEpoch) > 60L) {
    struct timeval tv;
    tv.tv_sec = (time_t)segundosEpoch;
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
    configurarZonaHorariaAR();
    bdHoraSincronizada = true;
  }
}

// Obtiene la estructura de fecha y hora local si el reloj ya fue sincronizado
inline bool obtenerHoraLocalStruct(struct tm &salidaTm) {
  time_t ahora = time(nullptr);
  if (ahora < 1700000000L)
    return false;
  localtime_r(&ahora, &salidaTm);
  bdHoraSincronizada = true;
  return true;
}

// Devuelve la fecha y hora actual en formato "AAAA-MM-DD HH:MM:SS"
inline String obtenerFechaHoraISO() {
  struct tm t;
  if (obtenerHoraLocalStruct(t)) {
    char texto[24];
    snprintf(texto, sizeof(texto), "%04d-%02d-%02d %02d:%02d:%02d",
             t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
             t.tm_sec);
    return String(texto);
  }
  unsigned long segundos = millis() / 1000;
  char texto[24];
  snprintf(texto, sizeof(texto), "2026-01-01 %02lu:%02lu:%02lu",
           (segundos / 3600) % 24, (segundos / 60) % 60, segundos % 60);
  return String(texto);
}

// Devuelve solo la hora actual en formato "HH:MM"
inline String obtenerHoraHHMM() {
  struct tm t;
  if (obtenerHoraLocalStruct(t)) {
    char texto[8];
    snprintf(texto, sizeof(texto), "%02d:%02d", t.tm_hour, t.tm_min);
    return String(texto);
  }
  return "--:--";
}

// Devuelve solo la fecha actual en formato "AAAA-MM-DD"
inline String obtenerFechaYYYYMMDD() {
  struct tm t;
  if (obtenerHoraLocalStruct(t)) {
    char texto[12];
    snprintf(texto, sizeof(texto), "%04d-%02d-%02d", t.tm_year + 1900,
             t.tm_mon + 1, t.tm_mday);
    return String(texto);
  }
  return "";
}

// Devuelve el dia de la semana ISO: Lunes = 1 ... Domingo = 7
inline int obtenerDiaSemanaISO() {
  struct tm t;
  if (!obtenerHoraLocalStruct(t))
    return 0;
  return (t.tm_wday == 0) ? 7 : t.tm_wday;
}

// -----------------------------------------------------------------------------
// 2. FUNCIONES DE BUSQUEDA RAPIDA EN MEMORIA RAM
// -----------------------------------------------------------------------------
inline int buscarIndiceAula(int id) {
  for (int i = 0; i < bdTotalAulas; i++) {
    if (bdAulas[i].id == id)
      return i;
  }
  return -1;
}

inline int buscarIndiceUsuario(int id) {
  for (int i = 0; i < bdTotalUsuarios; i++) {
    if (bdUsuarios[i].id == id)
      return i;
  }
  return -1;
}

inline int buscarIndicePerfilIr(int id) {
  for (int i = 0; i < bdTotalPerfilesIr; i++) {
    if (bdPerfilesIr[i].id == id)
      return i;
  }
  return -1;
}

// Convierte una cadena hexadecimal ("0xC1AA09F6" o "C1AA09F6") a entero de 64 bits
inline bool parsearCodigoHexIr(const String &textoHex, uint64_t &salidaValor) {
  String limpio = textoHex;
  limpio.trim();
  if (limpio.startsWith("0x") || limpio.startsWith("0X")) {
    limpio = limpio.substring(2);
  }
  limpio.trim();
  if (limpio.length() == 0 || limpio.length() > 16) {
    return false;
  }
  uint64_t acumulador = 0;
  for (unsigned int i = 0; i < limpio.length(); i++) {
    char c = limpio.charAt(i);
    uint8_t digito = 0;
    if (c >= '0' && c <= '9') digito = c - '0';
    else if (c >= 'a' && c <= 'f') digito = 10 + (c - 'a');
    else if (c >= 'A' && c <= 'F') digito = 10 + (c - 'A');
    else return false;
    acumulador = (acumulador << 4) | digito;
  }
  salidaValor = acumulador;
  return true;
}

// Sincroniza los nombres de marca y protocolo de un aula segun sus perfiles IR asignados
inline void sincronizarHardwareAula(RegistroAula &aula) {
  int idxAire = buscarIndicePerfilIr(aula.perfilAireId);
  if (idxAire >= 0 && bdPerfilesIr[idxAire].categoria == "aire") {
    aula.marcaAire = bdPerfilesIr[idxAire].nombre;
    aula.protoAire = bdPerfilesIr[idxAire].protocolo;
  }
  int idxProy = buscarIndicePerfilIr(aula.perfilProyId);
  if (idxProy >= 0 && bdPerfilesIr[idxProy].categoria == "proyector") {
    aula.marcaProy = bdPerfilesIr[idxProy].nombre;
    aula.protoProy = bdPerfilesIr[idxProy].protocolo;
  }
}

// Inicializa los perfiles infrarrojos predeterminados para aire y proyector
inline void cargarPerfilesIrPorDefecto() {
  bdTotalPerfilesIr = 0;

  // 1. Aire BGH / Star / Surrey / Midea (Protocolo COOLIX 24 bits con sintesis real)
  {
    RegistroPerfilIr &p = bdPerfilesIr[bdTotalPerfilesIr++];
    p = RegistroPerfilIr();
    p.id = 1;
    p.nombre = "BGH / Star";
    p.categoria = "aire";
    p.protocolo = "COOLIX";
    p.bits = 24;
    p.nativoCoolix = true;
    p.hexPrender = "0xB23F40";
    p.hexApagar = "0xB27BE0";
  }

  // 2. Proyector Epson Serie PowerLite (NEC 32 bits con preambulo y doble pulso)
  {
    RegistroPerfilIr &p = bdPerfilesIr[bdTotalPerfilesIr++];
    p = RegistroPerfilIr();
    p.id = 2;
    p.nombre = "Epson PowerLite";
    p.categoria = "proyector";
    p.protocolo = "EPSON_NEC";
    p.bits = 32;
    p.doblePulsoApagar = true;
    p.hexPreambulo = "0x81C00FF0";
    p.hexPrender = "0xC1AA09F6";
    p.hexApagar = "0xC1AA09F6";
    p.hexExtra1 = "0xC1AA9B64"; // HDMI 1
    p.hexExtra2 = "0xC1AA0CF3"; // HDMI 2
    p.hexExtra3 = "0xC1AAA659"; // VGA
    p.hexExtra4 = "0xC1AA49B6"; // Congelar
    p.hexExtra5 = "0xC1AAC936"; // Pantalla en negro / silencio
    p.hexVolMas = "0xC1AA19E6";
    p.hexVolMenos = "0xC1AA9966";
  }

  // 3. Aire Samsung Split (Protocolo SAMSUNG 32 bits)
  {
    RegistroPerfilIr &p = bdPerfilesIr[bdTotalPerfilesIr++];
    p = RegistroPerfilIr();
    p.id = 3;
    p.nombre = "Samsung Split";
    p.categoria = "aire";
    p.protocolo = "SAMSUNG";
    p.bits = 32;
    p.nativoCoolix = false;
    p.hexPrender = "0xE0E09966";
    p.hexApagar = "0xE0E019E6";
    p.hexExtra1 = "0xE0E048B7"; // Temp +
    p.hexExtra2 = "0xE0E008F7"; // Temp -
    p.hexExtra3 = "0xE0E0E01F"; // Modo
  }

  // 4. Proyector BenQ / ViewSonic DLP (Protocolo NEC 32 bits con doble pulso)
  {
    RegistroPerfilIr &p = bdPerfilesIr[bdTotalPerfilesIr++];
    p = RegistroPerfilIr();
    p.id = 4;
    p.nombre = "BenQ / ViewSonic";
    p.categoria = "proyector";
    p.protocolo = "NEC";
    p.bits = 32;
    p.doblePulsoApagar = true;
    p.hexPrender = "0x000C40BF";
    p.hexApagar = "0x000C40BF";
    p.hexExtra1 = "0x000CD02F"; // HDMI 1
    p.hexExtra2 = "0x000C30CF"; // HDMI 2
    p.hexExtra3 = "0x000C50AF"; // VGA
    p.hexExtra4 = "0x000C02FD"; // Congelar
    p.hexExtra5 = "0x000C28D7"; // Pantalla negra
    p.hexVolMas = "0x000C827D";
    p.hexVolMenos = "0x000CA25D";
  }

  bdSigPerfilIrId = 5;
}

inline int buscarIndiceUsuarioPorAula(int aulaId) {
  for (int i = 0; i < bdTotalUsuarios; i++) {
    if (bdUsuarios[i].aulaId == aulaId && bdUsuarios[i].rol == "aula")
      return i;
  }
  return -1;
}

inline String obtenerNombreAula(int aulaId) {
  if (aulaId <= 0)
    return "";
  int indice = buscarIndiceAula(aulaId);
  return (indice >= 0) ? bdAulas[indice].nombre : "";
}

// -----------------------------------------------------------------------------
// 3. REGISTRO DE EVENTOS DE AUDITORIA Y CAPTURAS INFRARROJAS
// -----------------------------------------------------------------------------
inline void registrarEventoLocal(const String &origen, const String &evento,
                                 const String &detalle, int aulaId = 0) {
  // Si el bufer esta lleno, se desplazan los eventos antiguos (cola circular)
  if (bdTotalEventos >= MAX_REGISTROS) {
    for (int i = 0; i < MAX_REGISTROS - 1; i++) {
      bdEventos[i] = bdEventos[i + 1];
    }
    bdTotalEventos = MAX_REGISTROS - 1;
  }
  RegistroEvento &reg = bdEventos[bdTotalEventos++];
  reg.id = bdSigEventoId++;
  reg.aulaId = aulaId;
  reg.origen = origen;
  reg.evento = evento;
  reg.detalle = detalle;
  reg.creadoEn = obtenerFechaHoraISO();
}

inline void registrarCapturaIRLocal(const String &protocolo,
                                    const String &valor, int bits) {
  if (bdTotalCapturas >= MAX_CAPTURAS) {
    for (int i = 0; i < MAX_CAPTURAS - 1; i++) {
      bdCapturas[i] = bdCapturas[i + 1];
    }
    bdTotalCapturas = MAX_CAPTURAS - 1;
  }
  RegistroCaptura &cap = bdCapturas[bdTotalCapturas++];
  cap.id = bdSigCapturaId++;
  cap.aulaId = ID_AULA_LOCAL;
  cap.protocolo = protocolo;
  cap.valor = valor;
  cap.bits = bits;
  cap.creadoEn = obtenerFechaHoraISO();
}

// -----------------------------------------------------------------------------
// 4. ADMINISTRACION DE SESIONES WEB EN MEMORIA (COOKIES)
// -----------------------------------------------------------------------------
inline RegistroSesion *buscarSesionPorId(const String &idSesion) {
  if (idSesion.length() < 8)
    return nullptr;
  for (int i = 0; i < MAX_SESIONES; i++) {
    if (bdSesiones[i].activa && bdSesiones[i].idSesion == idSesion) {
      bdSesiones[i].ultimoUsoMs = millis();
      return &bdSesiones[i];
    }
  }
  return nullptr;
}

inline RegistroSesion *crearSesion(int usuarioId) {
  // Busca un espacio libre o recicla la sesion mas antigua si se llego al
  // limite
  int lugar = -1;
  unsigned long masAntigua = ULONG_MAX;
  for (int i = 0; i < MAX_SESIONES; i++) {
    if (!bdSesiones[i].activa) {
      lugar = i;
      break;
    }
    if (bdSesiones[i].ultimoUsoMs < masAntigua) {
      masAntigua = bdSesiones[i].ultimoUsoMs;
      lugar = i;
    }
  }
  if (lugar < 0)
    lugar = 0;
  bdSesiones[lugar].activa = true;
  bdSesiones[lugar].idSesion = generarTokenHex(16);
  bdSesiones[lugar].tokenCsrf = generarTokenHex(16);
  bdSesiones[lugar].usuarioId = usuarioId;
  bdSesiones[lugar].ultimoUsoMs = millis();
  return &bdSesiones[lugar];
}

inline void destruirSesion(const String &idSesion) {
  for (int i = 0; i < MAX_SESIONES; i++) {
    if (bdSesiones[i].activa && bdSesiones[i].idSesion == idSesion) {
      bdSesiones[i].activa = false;
      bdSesiones[i].idSesion = "";
      bdSesiones[i].tokenCsrf = "";
    }
  }
}

// -----------------------------------------------------------------------------
// 5. VERIFICACION DE CREDENCIALES DE ACCESO
// -----------------------------------------------------------------------------
inline int autenticarUsuarioLocal(const String &usuarioIngresado,
                                  const String &claveIngresada,
                                  String &errorSalida) {
  String normalizado = normalizarCompacto(usuarioIngresado);
  String minusculas = aMinusculasRecortado(usuarioIngresado);
  if (normalizado.length() == 0) {
    errorSalida = "Ingrese usuario y contraseña.";
    return -1;
  }

  String hashIngresado = calcularHashSha256(claveIngresada);

  for (int i = 0; i < bdTotalUsuarios; i++) {
    RegistroUsuario &usr = bdUsuarios[i];
    if (aMinusculasRecortado(usr.usuario) == minusculas ||
        aMinusculasRecortado(usr.nombreCompleto) == minusculas ||
        normalizarCompacto(usr.usuario) == normalizado ||
        normalizarCompacto(usr.nombreCompleto) == normalizado) {
      if (!usr.activo) {
        errorSalida = "Esta cuenta de usuario se encuentra desactivada. "
                      "Contacte al administrador.";
        return -1;
      }
      if (usr.claveHash == hashIngresado) {
        return i;
      }
      errorSalida = "Credenciales incorrectas. Verifique usuario y contraseña.";
      return -1;
    }
  }
  errorSalida = "Credenciales incorrectas. Verifique usuario y contraseña.";
  return -1;
}

// -----------------------------------------------------------------------------
// 6. DATOS INICIALES DE FABRICA (PRIMERA EJECUCION O RESTAURACION)
// -----------------------------------------------------------------------------
inline void cargarDatosPorDefecto() {
  bdTotalAulas = 0;
  bdTotalTipos = 0;
  bdTotalHorarios = 0;
  bdTotalUsuarios = 0;
  bdTotalEventos = 0;
  cargarPerfilesIrPorDefecto();

  // Tres espacios iniciales de ejemplo
  {
    RegistroAula &a1 = bdAulas[bdTotalAulas++];
    a1.id = 1;
    a1.nombre = "Aula 101";
    a1.tipo = "Aula";
    a1.activa = true;
    a1.aireTemp = 24;
    a1.aireModo = "frio";
    a1.aireVentilador = "auto";
    a1.proyFuente = "hdmi1";
    a1.proyVolumen = 50;

    RegistroAula &a2 = bdAulas[bdTotalAulas++];
    a2.id = 2;
    a2.nombre = "Laboratorio 1 - Informática";
    a2.tipo = "Laboratorio";
    a2.activa = true;
    a2.aireTemp = 22;
    a2.aireModo = "frio";
    a2.aireVentilador = "medio";
    a2.proyFuente = "hdmi1";
    a2.proyVolumen = 60;

    RegistroAula &a3 = bdAulas[bdTotalAulas++];
    a3.id = 3;
    a3.nombre = "Taller de Electrónica";
    a3.tipo = "Taller";
    a3.activa = true;
    a3.aireTemp = 25;
    a3.aireModo = "frio";
    a3.aireVentilador = "auto";
    a3.proyFuente = "hdmi2";
    a3.proyVolumen = 40;
    bdSigAulaId = 4;
    for (int k = 0; k < bdTotalAulas; k++) {
      sincronizarHardwareAula(bdAulas[k]);
    }
  }

  // Seis categorias de espacio con iconos en espanol
  const char *nombresTipo[] = {"Aula", "Laboratorio", "Taller",
                               "SUM",  "Biblioteca",  "Otro"};
  const char *iconosTipo[] = {"ico-puerta",       "ico-procesador",
                              "ico-herramientas", "ico-personas",
                              "ico-libro",        "ico-edificio"};
  for (int i = 0; i < 6; i++) {
    RegistroTipo &tipo = bdTipos[bdTotalTipos++];
    tipo.id = i + 1;
    tipo.nombre = nombresTipo[i];
    tipo.icono = iconosTipo[i];
  }
  bdSigTipoId = 7;

  // Cuatro cuentas iniciales con contrasenas protegidas por SHA-256
  {
    RegistroUsuario &u1 = bdUsuarios[bdTotalUsuarios++];
    u1.id = 1;
    u1.aulaId = 0;
    u1.usuario = "admin";
    u1.claveHash = calcularHashSha256("admin123");
    u1.nombreCompleto = "Administrador General";
    u1.rol = "admin";
    u1.activo = true;

    RegistroUsuario &u2 = bdUsuarios[bdTotalUsuarios++];
    u2.id = 2;
    u2.aulaId = 1;
    u2.usuario = "aula101";
    u2.claveHash = calcularHashSha256("aula123");
    u2.nombreCompleto = "Aula 101";
    u2.rol = "aula";
    u2.activo = true;

    RegistroUsuario &u3 = bdUsuarios[bdTotalUsuarios++];
    u3.id = 3;
    u3.aulaId = 2;
    u3.usuario = "lab1";
    u3.claveHash = calcularHashSha256("lab123");
    u3.nombreCompleto = "Laboratorio 1 - Informática";
    u3.rol = "aula";
    u3.activo = true;

    RegistroUsuario &u4 = bdUsuarios[bdTotalUsuarios++];
    u4.id = 4;
    u4.aulaId = 3;
    u4.usuario = "taller1";
    u4.claveHash = calcularHashSha256("taller123");
    u4.nombreCompleto = "Taller de Electrónica";
    u4.rol = "aula";
    u4.activo = true;
    bdSigUsuarioId = 5;
  }

  bdSigHorarioId = 1;
  bdSigEventoId = 1;
  registrarEventoLocal(
      "sistema", "INICIO_ESP32",
      "Sistema Control de Aula inicializado en modo autonomo ESP32",
      ID_AULA_LOCAL);
}

// -----------------------------------------------------------------------------
// 7. PERSISTENCIA EN MEMORIA FLASH MEDIANTE LITTLEFS (/db.json)
// -----------------------------------------------------------------------------

// Guarda todas las tablas actuales en /db.json para conservarlas tras reinicios
inline bool guardarBaseDeDatos() {
  if (!bdLittleFsDisponible)
    return false;
  if (cbAntesDeEscribirFlash)
    cbAntesDeEscribirFlash();

  CA_DOC_JSON(doc, 32768);
  doc["na"] = bdSigAulaId;
  doc["nt"] = bdSigTipoId;
  doc["nh"] = bdSigHorarioId;
  doc["nu"] = bdSigUsuarioId;
  doc["np"] = bdSigPerfilIrId;
  doc["nl"] = bdSigEventoId;

  JsonArray arrAulas = CA_DEFINIR_ARR(doc, "aulas");
  for (int i = 0; i < bdTotalAulas; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrAulas);
    obj["id"] = bdAulas[i].id;
    obj["n"] = bdAulas[i].nombre;
    obj["t"] = bdAulas[i].tipo;
    obj["ac"] = bdAulas[i].activa ? 1 : 0;
    obj["pai"] = bdAulas[i].perfilAireId;
    obj["ppi"] = bdAulas[i].perfilProyId;
    obj["at"] = bdAulas[i].aireTemp;
    obj["am"] = bdAulas[i].aireModo;
    obj["af"] = bdAulas[i].aireVentilador;
    obj["pf"] = bdAulas[i].proyFuente;
    obj["pv"] = bdAulas[i].proyVolumen;
  }

  JsonArray arrPerfiles = CA_DEFINIR_ARR(doc, "perfiles_ir");
  for (int i = 0; i < bdTotalPerfilesIr; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrPerfiles);
    obj["id"] = bdPerfilesIr[i].id;
    obj["n"] = bdPerfilesIr[i].nombre;
    obj["cat"] = bdPerfilesIr[i].categoria;
    obj["pr"] = bdPerfilesIr[i].protocolo;
    obj["b"] = bdPerfilesIr[i].bits;
    obj["nc"] = bdPerfilesIr[i].nativoCoolix ? 1 : 0;
    obj["dp"] = bdPerfilesIr[i].doblePulsoApagar ? 1 : 0;
    if (bdPerfilesIr[i].hexPreambulo.length() > 0) obj["pre"] = bdPerfilesIr[i].hexPreambulo;
    if (bdPerfilesIr[i].hexPrender.length() > 0) obj["on"] = bdPerfilesIr[i].hexPrender;
    if (bdPerfilesIr[i].hexApagar.length() > 0) obj["off"] = bdPerfilesIr[i].hexApagar;
    if (bdPerfilesIr[i].hexExtra1.length() > 0) obj["e1"] = bdPerfilesIr[i].hexExtra1;
    if (bdPerfilesIr[i].hexExtra2.length() > 0) obj["e2"] = bdPerfilesIr[i].hexExtra2;
    if (bdPerfilesIr[i].hexExtra3.length() > 0) obj["e3"] = bdPerfilesIr[i].hexExtra3;
    if (bdPerfilesIr[i].hexExtra4.length() > 0) obj["e4"] = bdPerfilesIr[i].hexExtra4;
    if (bdPerfilesIr[i].hexExtra5.length() > 0) obj["e5"] = bdPerfilesIr[i].hexExtra5;
    if (bdPerfilesIr[i].hexVolMas.length() > 0) obj["vm"] = bdPerfilesIr[i].hexVolMas;
    if (bdPerfilesIr[i].hexVolMenos.length() > 0) obj["vn"] = bdPerfilesIr[i].hexVolMenos;
  }

  JsonArray arrTipos = CA_DEFINIR_ARR(doc, "tipos");
  for (int i = 0; i < bdTotalTipos; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrTipos);
    obj["id"] = bdTipos[i].id;
    obj["n"] = bdTipos[i].nombre;
    obj["ic"] = bdTipos[i].icono;
  }

  JsonArray arrHorarios = CA_DEFINIR_ARR(doc, "horarios");
  for (int i = 0; i < bdTotalHorarios; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrHorarios);
    obj["id"] = bdHorarios[i].id;
    obj["n"] = bdHorarios[i].nombre;
    obj["h"] = bdHorarios[i].hora;
    obj["d"] = bdHorarios[i].dias;
    obj["a"] = bdHorarios[i].accion;
    obj["ac"] = bdHorarios[i].activo ? 1 : 0;
    obj["ue"] = bdHorarios[i].ultimaEjecucion;
  }

  JsonArray arrUsuarios = CA_DEFINIR_ARR(doc, "usuarios");
  for (int i = 0; i < bdTotalUsuarios; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrUsuarios);
    obj["id"] = bdUsuarios[i].id;
    obj["ai"] = bdUsuarios[i].aulaId;
    obj["u"] = bdUsuarios[i].usuario;
    obj["p"] = bdUsuarios[i].claveHash;
    obj["nc"] = bdUsuarios[i].nombreCompleto;
    obj["r"] = bdUsuarios[i].rol;
    obj["ac"] = bdUsuarios[i].activo ? 1 : 0;
    if (bdUsuarios[i].preferenciasJson.length() > 0) {
      obj["pr"] = bdUsuarios[i].preferenciasJson;
    }
  }

  JsonArray arrEventos = CA_DEFINIR_ARR(doc, "logs");
  int inicioEvento = max(0, bdTotalEventos - MAX_REGISTROS_FLASH);
  for (int i = inicioEvento; i < bdTotalEventos; i++) {
    JsonObject obj = CA_AGREGAR_OBJ(arrEventos);
    obj["id"] = bdEventos[i].id;
    obj["ai"] = bdEventos[i].aulaId;
    obj["o"] = bdEventos[i].origen;
    obj["e"] = bdEventos[i].evento;
    obj["d"] = bdEventos[i].detalle;
    obj["c"] = bdEventos[i].creadoEn;
  }

  File archivo = LittleFS.open(RUTA_ARCHIVO_DB, "w");
  bool guardadoOk = false;
  if (archivo) {
    serializeJson(doc, archivo);
    archivo.close();
    guardadoOk = true;
  }

  if (cbDespuesDeEscribirFlash)
    cbDespuesDeEscribirFlash();
  return guardadoOk;
}

// Monta la particion LittleFS y recupera los datos guardados al encender el
// ESP32
inline void iniciarBaseDeDatos() {
  bdLittleFsDisponible =
      LittleFS.begin(true); // Formatea automaticamente si es la primera vez
  if (!bdLittleFsDisponible) {
    Serial.println(F(
        "[BD] Advertencia: LittleFS no disponible, funcionando solo en RAM."));
    cargarDatosPorDefecto();
    return;
  }

  if (!LittleFS.exists(RUTA_ARCHIVO_DB)) {
    Serial.println(F("[BD] Primera ejecucion: creando base de datos inicial en "
                     "LittleFS..."));
    cargarDatosPorDefecto();
    guardarBaseDeDatos();
    return;
  }

  File archivo = LittleFS.open(RUTA_ARCHIVO_DB, "r");
  if (!archivo || archivo.size() == 0) {
    if (archivo)
      archivo.close();
    cargarDatosPorDefecto();
    guardarBaseDeDatos();
    return;
  }

  CA_DOC_JSON(doc, 32768);
  DeserializationError errorLectura = deserializeJson(doc, archivo);
  archivo.close();
  if (errorLectura) {
    Serial.print(
        F("[BD] Error leyendo db.json, restaurando valores de fabrica: "));
    Serial.println(errorLectura.c_str());
    cargarDatosPorDefecto();
    guardarBaseDeDatos();
    return;
  }

  bdSigAulaId = doc["na"] | 4;
  bdSigTipoId = doc["nt"] | 7;
  bdSigHorarioId = doc["nh"] | 1;
  bdSigUsuarioId = doc["nu"] | 5;
  bdSigPerfilIrId = doc["np"] | 5;
  bdSigEventoId = doc["nl"] | 1;

  bdTotalPerfilesIr = 0;
  for (JsonObject obj : doc["perfiles_ir"].as<JsonArray>()) {
    if (bdTotalPerfilesIr >= MAX_PERFILES_IR)
      break;
    RegistroPerfilIr &p = bdPerfilesIr[bdTotalPerfilesIr++];
    p = RegistroPerfilIr();
    p.id = obj["id"] | bdTotalPerfilesIr;
    p.nombre = obj["n"] | "Perfil IR";
    p.categoria = obj["cat"] | "aire";
    p.protocolo = obj["pr"] | "NEC";
    p.bits = obj["b"] | 32;
    p.nativoCoolix = (obj["nc"] | 0) == 1;
    p.doblePulsoApagar = (obj["dp"] | 0) == 1;
    p.hexPreambulo = obj["pre"] | "";
    p.hexPrender = obj["on"] | "";
    p.hexApagar = obj["off"] | "";
    p.hexExtra1 = obj["e1"] | "";
    p.hexExtra2 = obj["e2"] | "";
    p.hexExtra3 = obj["e3"] | "";
    p.hexExtra4 = obj["e4"] | "";
    p.hexExtra5 = obj["e5"] | "";
    p.hexVolMas = obj["vm"] | "";
    p.hexVolMenos = obj["vn"] | "";
  }
  if (bdTotalPerfilesIr == 0) {
    cargarPerfilesIrPorDefecto();
  }

  bdTotalAulas = 0;
  for (JsonObject obj : doc["aulas"].as<JsonArray>()) {
    if (bdTotalAulas >= MAX_AULAS)
      break;
    RegistroAula &aula = bdAulas[bdTotalAulas++];
    aula.id = obj["id"] | bdTotalAulas;
    aula.nombre = obj["n"] | "Aula";
    aula.tipo = obj["t"] | "Aula";
    aula.activa = (obj["ac"] | 1) == 1;
    aula.perfilAireId = obj["pai"] | 1;
    aula.perfilProyId = obj["ppi"] | 2;
    aula.aireTemp = obj["at"] | 24;
    aula.aireModo = obj["am"] | "frio";
    aula.aireVentilador = obj["af"] | "auto";
    aula.proyFuente = obj["pf"] | "hdmi1";
    aula.proyVolumen = obj["pv"] | 50;
    sincronizarHardwareAula(aula);
    // Por seguridad electrica al encender el ESP32, los equipos inician
    // apagados
    aula.luces = 0;
    aula.aireEncendido = 0;
    aula.proyEncendido = 0;
    aula.proyCongelado = 0;
    aula.proySilencio = 0;
  }

  bdTotalTipos = 0;
  for (JsonObject obj : doc["tipos"].as<JsonArray>()) {
    if (bdTotalTipos >= MAX_TIPOS)
      break;
    RegistroTipo &tipo = bdTipos[bdTotalTipos++];
    tipo.id = obj["id"] | bdTotalTipos;
    tipo.nombre = obj["n"] | "Aula";
    tipo.icono = obj["ic"] | "ico-puerta";
  }

  bdTotalHorarios = 0;
  for (JsonObject obj : doc["horarios"].as<JsonArray>()) {
    if (bdTotalHorarios >= MAX_HORARIOS)
      break;
    RegistroHorario &hor = bdHorarios[bdTotalHorarios++];
    hor.id = obj["id"] | bdTotalHorarios;
    hor.nombre = obj["n"] | "Horario";
    hor.hora = obj["h"] | "18:30";
    hor.dias = obj["d"] | "1,2,3,4,5";
    hor.accion = obj["a"] | "todo";
    hor.activo = (obj["ac"] | 1) == 1;
    hor.ultimaEjecucion = obj["ue"] | "";
  }

  bdTotalUsuarios = 0;
  for (JsonObject obj : doc["usuarios"].as<JsonArray>()) {
    if (bdTotalUsuarios >= MAX_USUARIOS)
      break;
    RegistroUsuario &usr = bdUsuarios[bdTotalUsuarios++];
    usr.id = obj["id"] | bdTotalUsuarios;
    usr.aulaId = obj["ai"] | 0;
    usr.usuario = obj["u"] | "";
    usr.claveHash = obj["p"] | "";
    usr.nombreCompleto = obj["nc"] | "";
    usr.rol = obj["r"] | "aula";
    usr.activo = (obj["ac"] | 1) == 1;
    usr.preferenciasJson = obj["pr"] | "";
  }

  bdTotalEventos = 0;
  for (JsonObject obj : doc["logs"].as<JsonArray>()) {
    if (bdTotalEventos >= MAX_REGISTROS)
      break;
    RegistroEvento &ev = bdEventos[bdTotalEventos++];
    ev.id = obj["id"] | bdTotalEventos;
    ev.aulaId = obj["ai"] | 0;
    ev.origen = obj["o"] | "sistema";
    ev.evento = obj["e"] | "";
    ev.detalle = obj["d"] | "";
    ev.creadoEn = obj["c"] | "";
  }

  // Verificar integridad minima: debe haber al menos un aula y un administrador
  if (bdTotalAulas == 0 || bdTotalUsuarios == 0) {
    cargarDatosPorDefecto();
    guardarBaseDeDatos();
  } else {
    registrarEventoLocal(
        "sistema", "REINICIO_ESP32",
        "ESP32 encendido y base local recuperada desde LittleFS",
        ID_AULA_LOCAL);
    Serial.printf("[BD] Cargada desde LittleFS: %d aulas, %d usuarios, %d "
                  "horarios, %d eventos\n",
                  bdTotalAulas, bdTotalUsuarios, bdTotalHorarios,
                  bdTotalEventos);
  }
}

#endif // STORAGE_DB_H
