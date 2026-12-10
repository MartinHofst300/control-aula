#ifndef CONFIG_H
#define CONFIG_H

// =============================================================================
// PROYECTO: Control de Aula - MODO 100% AUTONOMO EN ESP32
// ARCHIVO: config.h
// Descripcion:
//   Centraliza toda la configuracion de red, pines de hardware y codigos
//   infrarrojos del microcontrolador ESP32.
//   El equipo no depende de servidores externos, Docker ni Internet:
//     - La interfaz web completa vive comprimida en memoria Flash (PROGMEM).
//     - La base de datos persistente vive en memoria Flash (LittleFS /db.json).
//     - Genera siempre su propia red Wi-Fi (Punto de Acceso) y opcionalmente
//       se conecta a una red Wi-Fi existente para sincronizar hora por NTP.
// =============================================================================

// -----------------------------------------------------------------------------
// 1. PUNTO DE ACCESO PROPIO DEL ESP32 (SIEMPRE ACTIVO)
//    Cualquier celular o computadora puede conectarse a esta red Wi-Fi y abrir:
//      http://192.168.4.1   o   http://controlaula.local
// -----------------------------------------------------------------------------
#define RED_AP_NOMBRE "ControlAula"
#define RED_AP_CLAVE "12345678"
#define CANAL_WIFI_AP 6
#define MAX_CLIENTES_AP 8
#define NOMBRE_MDNS "controlaula"
#define PUERTO_LOCAL_HTTP 80

// -----------------------------------------------------------------------------
// 2. REDES WI-FI CLIENTE OPCIONALES (MODO DUAL AP + CLIENTE)
//    Si alguna de estas redes esta disponible cerca, el ESP32 se conecta
//    automaticamente para ofrecer acceso desde la red escolar y sincronizar
//    el reloj interno mediante servidores NTP.
// -----------------------------------------------------------------------------
#define WIFI_RED_1 "Galaxydetincho"
#define WIFI_CLAVE_1 "12345678"

#define WIFI_RED_2 "Clarowifi"
#define WIFI_CLAVE_2 "Hofstetter07"

#define WIFI_RED_3 "LSEET1"
#define WIFI_CLAVE_3 "EdujhSqul9eh"

#define WIFI_RED_4 "Maestros"
#define WIFI_CLAVE_4 "Docentes_2025"

#define WIFI_RED_5 "Estudiantes"
#define WIFI_CLAVE_5 "Escuelas_2025"

#define WIFI_RED_6 "Vllamada"
#define WIFI_CLAVE_6 "Video_2025"

// -----------------------------------------------------------------------------
// 3. IDENTIDAD DEL AULA FISICA Y ZONA HORARIA
// -----------------------------------------------------------------------------
#define ID_AULA_LOCAL 1
#define VERSION_FIRMWARE "4.0.0-ESP32-LOCAL"

// Zona horaria de Argentina (UTC-3 = -10800 segundos, sin horario de verano)
#define DESFASE_GMT_SEG (-3 * 3600)
#define DESFASE_VERANO_SEG 0

// -----------------------------------------------------------------------------
// 4. ASIGNACION DE PINES DE HARDWARE (ESP32 DevKit V1 / NodeMCU-32S)
// -----------------------------------------------------------------------------
#define PIN_RELE_LUCES                                                         \
  26 // Salida digital para modulo rele de iluminacion (activo en ALTO)
#define PIN_EMISOR_IR                                                          \
  18 // Salida PWM 38 kHz hacia transistor BC337 y LEDs emisores IR
#define PIN_RECEPTOR_IR                                                        \
  15 // Entrada digital del receptor infrarrojo KY-022 (38 kHz)
#define PIN_LED_ESTADO                                                         \
  2 // LED azul integrado en la placa ESP32 indicador de estado

// -----------------------------------------------------------------------------
// 5. CODIGOS INFRARROJOS INTEGRADOS (PROYECTOR EPSON + AIRE BGH / STAR)
// -----------------------------------------------------------------------------
// Codigos para proyector Epson (protocolo NEC de 32 bits a 38 kHz)
#define CODIGO_PROYECTOR_PREAMBULO_DEF                                         \
  0x81C00FF0 // Preambulo requerido por proyectores Epson
#define CODIGO_PROYECTOR_PRENDER_DEF 0xC1AA09F6 // Encender proyector
#define CODIGO_PROYECTOR_APAGAR_DEF                                            \
  0xC1AA09F6 // Apagar proyector (requiere 2 pulsos con pausa de 2 s)
#define CODIGO_PROYECTOR_HDMI1_DEF 0xC1AA9B64 // Seleccionar entrada HDMI 1
#define CODIGO_PROYECTOR_HDMI2_DEF                                             \
  0xC1AA0CF3 // Seleccionar entrada HDMI 2 / Fuente
#define CODIGO_PROYECTOR_VGA_DEF                                               \
  0xC1AAA659 // Seleccionar entrada VGA / Computadora
#define CODIGO_PROYECTOR_CONGELAR_DEF                                          \
  0xC1AA49B6 // Congelar o reanudar imagen proyectada
#define CODIGO_PROYECTOR_SILENCIO_DEF                                          \
  0xC1AAC936 // Pantalla en negro y silencio (AV Mute)
#define CODIGO_PROYECTOR_VOL_MAS_DEF                                           \
  0xC1AA19E6 // Subir volumen (codigo principal)
#define CODIGO_PROYECTOR_VOL_MENOS_DEF                                         \
  0xC1AA9966 // Bajar volumen (codigo principal)
#define CODIGO_PROYECTOR_VOL_MAS_ALT                                           \
  0xC1AA4AB5 // Subir volumen (codigo alternativo de modelos Epson)
#define CODIGO_PROYECTOR_VOL_MENOS_ALT                                         \
  0xC1AA4EB1 // Bajar volumen (codigo alternativo de modelos Epson)
#define CODIGO_PROYECTOR_ACEPTAR_DEF                                           \
  0xC1AA0DF2 // Boton Aceptar / Ajuste automatico

#define REPETICIONES_PROYECTOR_APAGAR                                          \
  2 // Cantidad de pulsos para confirmar apagado Epson
#define PAUSA_PROYECTOR_APAGAR_MS                                              \
  2000 // Espera en milisegundos entre el 1er y 2do pulso

// Codigos para aire acondicionado BGH / Star (protocolo COOLIX de 24 bits a 38
// kHz)
#define CODIGO_AIRE_PRENDER_DEF 0xB23F40 // Encender aire acondicionado
#define CODIGO_AIRE_APAGAR_DEF 0xB27BE0  // Apagar aire acondicionado

#endif // CONFIG_H
