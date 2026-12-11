#!/usr/bin/env python3
"""
=============================================================================
GENERADOR DE RECURSOS WEB COMPRIMIDOS (GZIP -> PROGMEM) PARA ESP32 AUTONOMO
=============================================================================
Este script lee los archivos fuente de la interfaz web en la carpeta web_src/
(HTML, CSS, JavaScript, iconos e instalador Android .apk), los minifica, los
comprime con GZIP nivel 9 y genera el archivo de cabecera C++:
    control_aula/web_assets.h

De esta forma el microcontrolador ESP32 almacena toda la aplicacion web dentro
de su memoria Flash interna y la sirve directamente sin depender de Internet,
servidores externos ni librerias CDN.
=============================================================================
"""

import gzip
import pathlib
import re

# Rutas principales del proyecto relativas a este script
CARPETA_BASE = pathlib.Path(__file__).resolve().parent
CARPETA_WEB_FUENTE = CARPETA_BASE / "web_src"
ARCHIVO_CABECERA_SALIDA = CARPETA_BASE / "control_aula" / "web_assets.h"

# ---------------------------------------------------------------------------
# 1. ESTILOS BASE EN ESPANOL (100% SIN CONEXION, MODO CLARO Y OSCURO)
#    Reemplaza las utilidades de grilla, tarjetas, botones, tablas y formularios
#    sin necesidad de descargar hojas de estilo desde Internet.
# ---------------------------------------------------------------------------
ESTILOS_BASE_OFFLINE = r"""
/* Reinicio base y tipografia global */
*,*::before,*::after{box-sizing:border-box}
html{-webkit-text-size-adjust:100%}
body{margin:0;font-family:var(--fuente-sans);color:var(--texto-principal);background-color:var(--fondo-base)}
h1,h2,h3,h4,h5,h6,.titulo-5,.titulo-6{margin-top:0;margin-bottom:.5rem;font-weight:600;line-height:1.25;color:inherit}
.titulo-5,h5{font-size:1.15rem}.titulo-6,h6{font-size:1rem}
p{margin-top:0;margin-bottom:.5rem}
small,.texto-chico{font-size:.84em}
a{color:var(--color-primario);text-decoration:none}
a:hover{text-decoration:underline}
button,input,select,textarea{font-family:inherit;font-size:inherit;line-height:inherit;margin:0}
button{cursor:pointer}

/* Iconos vectoriales SVG insertados en linea */
.icono-svg{display:inline-block;width:1em;height:1em;vertical-align:-0.14em;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round;flex-shrink:0}
.icono-svg.relleno-solido{fill:currentColor;stroke:none}

/* Tamanos de texto y pesos tipograficos */
.tam-2{font-size:1.75rem!important}.tam-4{font-size:1.35rem!important}.tam-5{font-size:1.15rem!important}
.peso-medio{font-weight:500!important}.peso-semi{font-weight:600!important}.peso-negrita{font-weight:700!important}
.opacidad-75{opacity:.75!important}

/* Alineacion y colores de texto */
.texto-centro{text-align:center!important}.texto-derecha{text-align:right!important}
.texto-blanco{color:#fff!important}
.texto-primario{color:var(--color-primario)!important}
.texto-secundario{color:var(--texto-secundario)!important}
.texto-exito{color:var(--color-exito)!important}
.texto-peligro{color:var(--color-peligro)!important}

/* Fondos, bordes, redondeos y sombras */
.fondo-superficie{background-color:var(--fondo-superficie)!important}
.fondo-pagina{background-color:var(--fondo-base)!important}
.fondo-primario{background-color:var(--color-primario)!important}
.borde{border:1px solid var(--borde-sutil)!important}
.sin-borde{border:0!important}
.borde-arriba{border-top:1px solid var(--borde-sutil)!important}
.borde-primario{border-color:var(--color-primario)!important}
.borde-2{border-width:2px!important}
.redondeado-2{border-radius:.375rem!important}.redondeado-3{border-radius:.5rem!important}.redondeado-pildora{border-radius:50rem!important}
.sombra-chica{box-shadow:0 .125rem .35rem rgba(0,0,0,.08)!important}
.sombra{box-shadow:0 .5rem 1.5rem rgba(0,0,0,.2)!important}

/* Contenedores y utilidades Flexbox */
.contenedor{width:100%;margin-left:auto;margin-right:auto;padding-left:12px;padding-right:12px}
.ancho-100{width:100%!important}.alto-pantalla{min-height:100vh!important}
.bloque{display:block!important}.caja-flex{display:flex!important}.linea-flex{display:inline-flex!important}
.flex-columna{flex-direction:column!important}.flex-envolver{flex-wrap:wrap!important}
.flex-crecer{flex-grow:1!important}.flex-fijo{flex-shrink:0!important}
.alinear-centro{align-items:center!important}.alinear-inicio{align-items:flex-start!important}.alinear-fin{align-items:flex-end!important}.alinear-medio{vertical-align:middle!important}
.justificar-centro{justify-content:center!important}.justificar-extremos{justify-content:space-between!important}
.separacion-1{gap:.25rem!important}.separacion-2{gap:.5rem!important}

/* Margenes y rellenos */
.margen-0{margin:0!important}.margen-abajo-0{margin-bottom:0!important}.margen-abajo-1{margin-bottom:.25rem!important}.margen-abajo-2{margin-bottom:.5rem!important}.margen-abajo-3{margin-bottom:1rem!important}.margen-abajo-4{margin-bottom:1.5rem!important}
.margen-arriba-2{margin-top:.5rem!important}.margen-arriba-3{margin-top:1rem!important}.margen-arriba-4{margin-top:1.5rem!important}.margen-arriba-auto{margin-top:auto!important}
.margen-der-1{margin-right:.25rem!important}.margen-der-2{margin-right:.5rem!important}.margen-vert-1{margin-top:.25rem!important;margin-bottom:.25rem!important}
.relleno-3{padding:1rem!important}.relleno-4{padding:1.5rem!important}
.relleno-x-2{padding-left:.5rem!important;padding-right:.5rem!important}.relleno-x-3{padding-left:.9rem!important;padding-right:.9rem!important}
.relleno-y-1{padding-top:.25rem!important;padding-bottom:.25rem!important}.relleno-y-2{padding-top:.5rem!important;padding-bottom:.5rem!important}.relleno-y-3{padding-top:1rem!important;padding-bottom:1rem!important}.relleno-y-4{padding-top:1.5rem!important;padding-bottom:1.5rem!important}
.relleno-arriba-1{padding-top:.25rem!important}.relleno-arriba-2{padding-top:.5rem!important}.relleno-arriba-3{padding-top:1rem!important}

/* Tarjetas */
.tarjeta{background-color:var(--fondo-tarjeta);border:1px solid var(--borde-sutil);border-radius:var(--radio-medio);position:relative;display:flex;flex-direction:column;min-width:0;word-wrap:break-word}
.tarjeta-cabecera{padding:.75rem 1rem;border-bottom:1px solid var(--borde-sutil);border-radius:calc(var(--radio-medio) - 1px) calc(var(--radio-medio) - 1px) 0 0}
.tarjeta-cuerpo{flex:1 1 auto;padding:1.25rem}
.tarjeta-pie{padding:.6rem 1rem;border-top:1px solid var(--borde-sutil);border-radius:0 0 calc(var(--radio-medio) - 1px) calc(var(--radio-medio) - 1px)}

/* Insignias de estado */
.insignia{display:inline-flex;align-items:center;gap:4px;padding:.3em .6em;font-size:.75em;font-weight:700;line-height:1;text-align:center;white-space:nowrap;vertical-align:baseline;border-radius:.375rem}
.insignia-primaria{color:#fff!important;background-color:var(--color-primario)!important}
.insignia-secundaria{color:#fff!important;background-color:#6c757d!important}
.insignia-exito{color:#fff!important;background-color:#198754!important}
.insignia-peligro{color:#fff!important;background-color:#dc3545!important}
.insignia-advertencia{color:#111!important;background-color:#ffc107!important}
.insignia-info{color:#052c65!important;background-color:#0dcaf0!important}
.insignia-clara{color:var(--texto-principal)!important;background-color:var(--fondo-sutil)!important}

/* Botones y grupos de botones */
.boton{display:inline-flex;align-items:center;justify-content:center;gap:6px;padding:.45rem .85rem;font-size:.9rem;font-weight:500;line-height:1.4;color:var(--texto-principal);text-align:center;text-decoration:none;vertical-align:middle;cursor:pointer;user-select:none;background-color:transparent;border:1px solid transparent;border-radius:.375rem;transition:color .15s,background-color .15s,border-color .15s,opacity .15s}
.boton:hover{text-decoration:none}
.boton:disabled{opacity:.6;pointer-events:none}
.boton-chico{padding:.28rem .6rem;font-size:.82rem;border-radius:.3rem}
.boton-primario{color:#fff;background-color:var(--color-primario);border-color:var(--color-primario)}
.boton-primario:hover{background-color:var(--color-primario-hover);border-color:var(--color-primario-hover);color:#fff}
.boton-exito{color:#fff;background-color:#198754;border-color:#198754}
.boton-exito:hover{background-color:#157347;border-color:#146c43;color:#fff}
.boton-peligro{color:#fff;background-color:#dc3545;border-color:#dc3545}
.boton-peligro:hover{background-color:#bb2d3b;border-color:#b02a37;color:#fff}
.boton-borde-primario{color:var(--color-primario);border-color:var(--color-primario)}
.boton-borde-primario:hover{color:#fff;background-color:var(--color-primario);border-color:var(--color-primario)}
.boton-borde-secundario{color:var(--texto-secundario);border-color:var(--borde-sutil)}
.boton-borde-secundario:hover,.boton-borde-secundario.activo{color:#fff;background-color:#6c757d;border-color:#6c757d}
.boton-borde-exito{color:#198754;border-color:#198754}
.boton-borde-exito:hover{color:#fff;background-color:#198754;border-color:#198754}
.boton-borde-peligro{color:#dc3545;border-color:#dc3545}
.boton-borde-peligro:hover{color:#fff;background-color:#dc3545;border-color:#dc3545}
.boton-borde-advertencia{color:#b45309;border-color:#d97706}
.boton-borde-advertencia:hover{color:#000;background-color:#ffc107;border-color:#ffc107}
html[data-tema="oscuro"] .boton-borde-advertencia{color:#ffc107;border-color:#ffc107}
.boton-borde-info{color:#0aa2c0;border-color:#0dcaf0}
.boton-borde-info:hover{color:#000;background-color:#0dcaf0;border-color:#0dcaf0}
.grupo-botones{display:inline-flex;vertical-align:middle}
.grupo-botones>.boton{border-radius:0;margin-left:-1px}
.grupo-botones>.boton:first-child{margin-left:0;border-top-left-radius:.3rem;border-bottom-left-radius:.3rem}
.grupo-botones>.boton:last-child{border-top-right-radius:.3rem;border-bottom-right-radius:.3rem}
.boton-cerrar{width:28px;height:28px;padding:0;background:transparent;border:0;color:var(--texto-secundario);font-size:20px;line-height:1;display:inline-flex;align-items:center;justify-content:center;border-radius:4px}
.boton-cerrar::before{content:"\00d7"}
.boton-cerrar:hover{background-color:var(--fondo-sutil);color:var(--texto-principal)}

/* Campos de formulario y grupos de entrada */
.etiqueta-campo{display:inline-block;margin-bottom:.3rem;font-size:.85rem;font-weight:500}
.campo-texto,.campo-selector{display:block;width:100%;padding:.42rem .7rem;font-size:.9rem;line-height:1.45;color:var(--texto-principal);background-color:var(--fondo-campo);border:1px solid var(--borde-sutil);border-radius:.375rem;outline:none;transition:border-color .15s,box-shadow .15s}
.campo-texto:focus,.campo-selector:focus{border-color:var(--color-primario);box-shadow:0 0 0 .2rem var(--color-primario-brillo)}
.campo-chico,.selector-chico{padding:.26rem .55rem;font-size:.84rem;border-radius:.3rem}
.campo-color{width:44px;height:32px;padding:2px;cursor:pointer}
.barra-rango{width:100%;height:1.2rem;accent-color:var(--color-primario);cursor:pointer}
.casilla-marca{width:1.15em;height:1.15em;accent-color:var(--color-primario);cursor:pointer}
.grupo-entrada{position:relative;display:flex;flex-wrap:nowrap;align-items:stretch;width:100%}
.grupo-entrada>.campo-texto,.grupo-entrada>.campo-selector{position:relative;flex:1 1 auto;width:1%;min-width:0}
.texto-grupo-entrada{display:flex;align-items:center;padding:.4rem .65rem;font-size:.88rem;color:var(--texto-secundario);background-color:var(--fondo-sutil);border:1px solid var(--borde-sutil);border-radius:.375rem 0 0 .375rem;white-space:nowrap}
.grupo-entrada-chico>.texto-grupo-entrada,.grupo-entrada-chico>.campo-texto,.grupo-entrada-chico>.campo-selector{padding:.26rem .55rem;font-size:.84rem}
.grupo-entrada>:not(:first-child){margin-left:-1px;border-top-left-radius:0;border-bottom-left-radius:0}
.grupo-entrada>:not(:last-child){border-top-right-radius:0;border-bottom-right-radius:0}

/* Tablas, pestanas y alertas */
.tabla-desplazable{overflow-x:auto;-webkit-overflow-scrolling:touch}
.tabla{width:100%;margin-bottom:0;color:var(--texto-principal);border-collapse:collapse;font-size:.9rem}
.tabla th,.tabla td{padding:.65rem .75rem;border-bottom:1px solid var(--borde-sutil);text-align:left}
.tabla-resaltada tbody tr:hover{background-color:var(--fondo-sutil)}
.navegacion{display:flex;flex-wrap:wrap;padding-left:0;margin-bottom:0;list-style:none}
.alerta{position:relative;padding:.65rem .9rem;margin-bottom:1rem;border:1px solid transparent;border-radius:.375rem}
.alerta-error{color:var(--texto-alerta-peligro);background-color:var(--color-peligro-fondo);border-color:var(--color-peligro)}
.pildora-esp32-local{display:inline-flex;align-items:center;gap:5px;padding:3px 9px;border-radius:50rem;font-size:11px;font-weight:700;background:rgba(13,110,253,.12);color:var(--color-primario);border:1px solid var(--borde-destacado)}
"""

# ---------------------------------------------------------------------------
# 2. BIBLIOTECA DE ICONOS SVG EN LINEA (100% EN ESPANOL, SIN DESCARGAS EXTERNAS)
#    Convierte automaticamente cada etiqueta <i class="icono ico-..."> en un
#    icono vectorial SVG nitido. Incluye compatibilidad con nombres heredados.
# ---------------------------------------------------------------------------
ICONOS_SVG_JS = r"""
(function(){
// Diccionario de trazos vectoriales SVG en espanol
const TRAZOS={
'libro':'<path d="M4 19.5A2.5 2.5 0 0 1 6.5 17H20"/><path d="M6.5 2H20v20H6.5A2.5 2.5 0 0 1 4 19.5v-15A2.5 2.5 0 0 1 6.5 2z"/>',
'ingresar':'<path d="M15 3h4a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2h-4"/><polyline points="10 17 15 12 10 7"/><line x1="15" y1="12" x2="3" y2="12"/>',
'salir':'<path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4"/><polyline points="16 17 21 12 16 7"/><line x1="21" y1="12" x2="9" y2="12"/>',
'maletin':'<rect x="2" y="7" width="20" height="14" rx="2"/><path d="M16 7V5a2 2 0 0 0-2-2h-4a2 2 0 0 0-2 2v2"/>',
'edificio':'<rect x="4" y="2" width="16" height="20" rx="2"/><path d="M9 22v-4h6v4M8 6h.01M16 6h.01M12 6h.01M8 10h.01M16 10h.01M12 10h.01M8 14h.01M16 14h.01M12 14h.01"/>',
'edificio-config':'<rect x="3" y="3" width="14" height="18" rx="2"/><path d="M7 7h2m-2 4h2m-2 4h2m4-8h1m-1 4h1"/><circle cx="18" cy="17" r="3"/>',
'tilde-llena':'<circle cx="12" cy="12" r="10"/><polyline points="8 12 11 15 16 9"/>',
'tilde':'<polyline points="20 6 9 17 4 12"/>',
'tilde-circulo':'<path d="M22 11.08V12a10 10 0 1 1-5.93-9.14"/><polyline points="22 4 12 14.01 9 11.01"/>',
'contraste':'<circle cx="12" cy="12" r="9"/><path d="M12 3a9 9 0 0 1 0 18z" fill="currentColor"/>',
'reloj':'<circle cx="12" cy="12" r="9"/><polyline points="12 7 12 12 15 14"/>',
'reloj-lleno':'<circle cx="12" cy="12" r="9"/><polyline points="12 7 12 12 15 14"/>',
'historial':'<path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5"/><polyline points="12 7 12 12 15 14"/>',
'procesador':'<rect x="5" y="5" width="14" height="14" rx="2"/><rect x="9" y="9" width="6" height="6"/><path d="M9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3M19 9h3m-3 6h3"/>',
'puerta':'<path d="M13 4h3a2 2 0 0 1 2 2v14"/><path d="M2 20h20"/><path d="M13 20V3L6 5v15"/><circle cx="10" cy="12" r=".8"/>',
'pizarra':'<rect x="3" y="4" width="18" height="12" rx="1"/><path d="M12 16v5m-5 0 3-5m7 5-3-5M12 2v2"/>',
'advertencia':'<path d="M10.29 3.86 1.82 18a2 2 0 0 0 1.71 3h16.94a2 2 0 0 0 1.71-3L13.71 3.86a2 2 0 0 0-3.42 0z"/><line x1="12" y1="9" x2="12" y2="13"/><line x1="12" y1="17" x2="12.01" y2="17"/>',
'ojo-tachado':'<path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19"/><line x1="1" y1="1" x2="23" y2="23"/>',
'planilla':'<path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/><line x1="8" y1="13" x2="16" y2="13"/><line x1="8" y1="17" x2="16" y2="17"/><line x1="12" y1="11" x2="12" y2="19"/>',
'pelicula':'<rect x="2" y="4" width="20" height="16" rx="2"/><path d="M7 4v16M17 4v16M2 8h5m10 0h5M2 12h20M2 16h5m10 0h5"/>',
'engranaje':'<circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33h.08a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82v.08a1.65 1.65 0 0 0 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"/>',
'red-local':'<rect x="3" y="4" width="18" height="8" rx="2"/><circle cx="7" cy="8" r="1"/><path d="M12 12v4M6 20h12M12 16v4"/>',
'hdmi':'<path d="M4 9h16v4l-2 2H6l-2-2V9z"/><line x1="8" y1="12" x2="16" y2="12"/>',
'casa':'<path d="M3 10.5 12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"/>',
'registro':'<rect x="4" y="3" width="16" height="18" rx="2"/><path d="M8 8h8M8 12h8M8 16h5"/>',
'llave':'<circle cx="8" cy="14" r="4"/><path d="M11 11l9-9m-3 3 2 2m-4-1 2 2"/>',
'lampara':'<path d="M9 18h6m-5 3h4M12 2a7 7 0 0 0-4 12.7V16a1 1 0 0 0 1 1h6a1 1 0 0 0 1-1v-1.3A7 7 0 0 0 12 2z"/>',
'lampara-llena':'<path d="M9 18h6m-5 3h4"/><path d="M12 2a7 7 0 0 0-4 12.7V16a1 1 0 0 0 1 1h6a1 1 0 0 0 1-1v-1.3A7 7 0 0 0 12 2z" fill="currentColor"/>',
'lampara-apagada':'<path d="M9 18h6m-5 3h4M12 2a7 7 0 0 1 5.6 11.2M7.5 13.5A7 7 0 0 1 6 7"/><line x1="2" y1="2" x2="22" y2="22"/>',
'candado':'<rect x="4" y="11" width="16" height="10" rx="2"/><path d="M8 11V7a4 4 0 0 1 8 0v4"/>',
'luna':'<path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/>',
'academico':'<polygon points="12 3 2 8 12 13 22 8 12 3"/><path d="M6 10.5V16c0 1.7 2.7 3 6 3s6-1.3 6-3v-5.5"/>',
'paleta':'<circle cx="12" cy="12" r="9"/><circle cx="9" cy="10" r="1" fill="currentColor"/><circle cx="12" cy="8" r="1" fill="currentColor"/><circle cx="15" cy="10" r="1" fill="currentColor"/><circle cx="15" cy="14" r="1" fill="currentColor"/>',
'pausa':'<circle cx="12" cy="12" r="9"/><line x1="10" y1="9" x2="10" y2="15"/><line x1="14" y1="9" x2="14" y2="15"/>',
'computadora':'<rect x="2" y="4" width="14" height="11" rx="1"/><path d="M6 19h6m-3-4v4"/><rect x="18" y="4" width="4" height="15" rx="1"/>',
'monitor':'<rect x="2" y="4" width="20" height="12" rx="2"/><path d="M8 20h8m-4-4v4"/>',
'lapiz':'<path d="M12 20h9"/><path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4z"/>',
'personas':'<circle cx="9" cy="7" r="3"/><path d="M3 20v-1a4 4 0 0 1 4-4h4a4 4 0 0 1 4 4v1"/><circle cx="17" cy="8" r="2.5"/><path d="M17 14a4 4 0 0 1 4 4v2"/>',
'persona':'<circle cx="12" cy="7" r="4"/><path d="M5 21v-2a5 5 0 0 1 5-5h4a5 5 0 0 1 5 5v2"/>',
'credencial':'<rect x="4" y="3" width="16" height="18" rx="2"/><circle cx="12" cy="10" r="3"/><path d="M8 18a4 4 0 0 1 8 0"/>',
'persona-tilde':'<circle cx="9" cy="7" r="4"/><path d="M3 21v-2a5 5 0 0 1 5-5h2"/><polyline points="15 16 17 18 21 14"/>',
'persona-config':'<circle cx="9" cy="7" r="4"/><path d="M3 21v-2a5 5 0 0 1 5-5h2"/><circle cx="18" cy="17" r="2.5"/>',
'reproducir':'<polygon points="6 4 20 12 6 20 6 4" fill="currentColor"/>',
'mas-circulo':'<circle cx="12" cy="12" r="9"/><line x1="12" y1="8" x2="12" y2="16"/><line x1="8" y1="12" x2="16" y2="12"/>',
'encendido':'<path d="M18.36 6.64a9 9 0 1 1-12.73 0"/><line x1="12" y1="2" x2="12" y2="12"/>',
'proyector':'<rect x="2" y="7" width="20" height="10" rx="2"/><circle cx="16" cy="12" r="2.5"/><path d="M6 12h4M6 17v2m12-2v2"/>',
'proyector-lleno':'<rect x="2" y="7" width="20" height="10" rx="2"/><circle cx="16" cy="12" r="2.5" fill="currentColor"/><path d="M6 12h4M6 17v2m12-2v2"/>',
'buscar':'<circle cx="11" cy="11" r="7"/><line x1="21" y1="21" x2="16.65" y2="16.65"/>',
'escudo-tilde':'<path d="M12 2 4 5v6c0 5.5 3.4 10 8 11 4.6-1 8-5.5 8-11V5l-8-3z"/><polyline points="9 12 11 14 15 10"/>',
'escudo-candado':'<path d="M12 2 4 5v6c0 5.5 3.4 10 8 11 4.6-1 8-5.5 8-11V5l-8-3z"/><rect x="9" y="11" width="6" height="5" rx="1"/><path d="M10.5 11V9.5a1.5 1.5 0 0 1 3 0V11"/>',
'controles':'<line x1="4" y1="6" x2="20" y2="6"/><circle cx="9" cy="6" r="2"/><line x1="4" y1="12" x2="20" y2="12"/><circle cx="15" cy="12" r="2"/><line x1="4" y1="18" x2="20" y2="18"/><circle cx="11" cy="18" r="2"/>',
'copo-nieve':'<path d="M12 2v20M2 12h20M4.9 4.9l14.2 14.2M19.1 4.9 4.9 19.1"/>',
'detener':'<circle cx="12" cy="12" r="9"/><rect x="9" y="9" width="6" height="6"/>',
'sol':'<circle cx="12" cy="12" r="4"/><path d="M12 2v2m0 16v2M4.9 4.9l1.4 1.4m11.4 11.4 1.4 1.4M2 12h2m16 0h2M4.9 19.1l1.4-1.4m11.4-11.4 1.4-1.4"/>',
'termometro':'<path d="M14 14.76V5a2 2 0 0 0-4 0v9.76a4 4 0 1 0 4 0z"/>',
'termometro-sol':'<path d="M14 14.76V5a2 2 0 0 0-4 0v9.76a4 4 0 1 0 4 0z"/><path d="M18 6h2M18 10h2"/>',
'herramientas':'<path d="M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.77-3.77a6 6 0 0 1-7.94 7.94l-6.91 6.91a2.12 2.12 0 0 1-3-3l6.91-6.91a6 6 0 0 1 7.94-7.94l-3.76 3.76z"/>',
'basura':'<polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6m3 0V4a1 1 0 0 1 1-1h6a1 1 0 0 1 1 1v2"/>',
'volumen-silencio':'<polygon points="11 5 6 9 2 9 2 15 6 15 11 19 11 5"/><line x1="23" y1="9" x2="17" y2="15"/><line x1="17" y1="9" x2="23" y2="15"/>',
'volumen-alto':'<polygon points="11 5 6 9 2 9 2 15 6 15 11 19 11 5"/><path d="M15.5 8.5a5 5 0 0 1 0 7m3-10a9 9 0 0 1 0 13"/>',
'wifi':'<path d="M5 12.55a11 11 0 0 1 14.08 0M1.42 9a16 16 0 0 1 21.16 0M8.53 16.11a6 6 0 0 1 6.95 0"/><circle cx="12" cy="20" r="1" fill="currentColor"/>',
'viento':'<path d="M9.59 4.59A2 2 0 1 1 11 8H2m10.59 11.41A2 2 0 1 0 14 16H2m15.73-8.27A2.5 2.5 0 1 1 19.5 12H2"/>',
'telefono':'<rect x="6" y="2" width="12" height="20" rx="2"/><line x1="12" y1="18" x2="12.01" y2="18"/>',
'remoto':'<rect x="7" y="4" width="10" height="18" rx="3"/><circle cx="12" cy="9" r="1.5"/><path d="M10 14h.01M14 14h.01M10 17h.01M14 17h.01M9.5 2a4 4 0 0 1 5 0"/>',
'onda':'<path d="M2 12h2m16 0h2M6 8a6 6 0 0 1 12 0M8.5 11a3.5 3.5 0 0 1 7 0"/><circle cx="12" cy="15" r="1.5" fill="currentColor"/>',
'fuego':'<path d="M12 2c.5 3.5 4 5 4 9a4 4 0 1 1-8 0c0-2 1-3.5 2-5 .5 1.5 2 2 2 2s0-3.5 0-6z"/>',
'mas':'<line x1="12" y1="5" x2="12" y2="19"/><line x1="5" y1="12" x2="19" y2="12"/>',
'menos':'<line x1="5" y1="12" x2="19" y2="12"/>',
'ojo':'<path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/>'
};
// Compatibilidad con nombres heredados guardados previamente en la memoria Flash
const ALIAS={'door-open':'puerta','cpu':'procesador','tools':'herramientas','people':'personas','book':'libro','building':'edificio','briefcase':'maletin','pc-display':'computadora','easel2':'pizarra','mortarboard':'academico','house-door':'casa'};
function dibujarIconos(raiz){
  (raiz||document).querySelectorAll('i.icono').forEach(el=>{
    if(el.dataset.iconoListo)return;
    const clase=Array.from(el.classList).find(x=>(x.startsWith('ico-')||x.startsWith('bi-'))&&x!=='icono');
    let clave=clase?(clase.startsWith('ico-')?clase.slice(4):clase.slice(3)):'';
    if(ALIAS[clave])clave=ALIAS[clave];
    el.dataset.iconoListo='1';
    el.innerHTML='<svg class="icono-svg" viewBox="0 0 24 24" aria-hidden="true">'+(TRAZOS[clave]||TRAZOS['edificio'])+'</svg>';
  });
}
window.__dibujarIconos=dibujarIconos;
if(document.readyState==='loading'){document.addEventListener('DOMContentLoaded',()=>dibujarIconos(document));}else{dibujarIconos(document);}
new MutationObserver(muts=>{muts.forEach(m=>m.addedNodes.forEach(n=>{if(n.nodeType===1){if(n.matches&&n.matches('i.icono'))dibujarIconos(n.parentNode);else dibujarIconos(n);}}));}).observe(document.documentElement,{childList:true,subtree:true});
})();
"""

# ---------------------------------------------------------------------------
# 3. PANTALLA DE INICIO DE SESION (100% EN ESPANOL Y SIN CONEXION)
# ---------------------------------------------------------------------------
HTML_LOGIN = r"""<!DOCTYPE html>
<html lang="es" data-tema="claro" data-acento="azul" data-fuente="sans" data-densidad="comoda" data-contraste="normal" data-movimiento="normal">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1.0,viewport-fit=cover">
<meta name="theme-color" content="#1e293b">
<meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-title" content="Control Aula">
<link rel="manifest" href="manifest.json">
<link rel="icon" type="image/svg+xml" href="assets/icons/icon.svg">
<link rel="apple-touch-icon" href="assets/icons/icon-192.png">
<title>Acceso | Control de Aula</title>
<script>
(function(){try{var p=JSON.parse(localStorage.getItem('control_aula_prefs_v3')||'{}'),r=document.documentElement,t=p.tema||'claro';if(t==='auto')t=(window.matchMedia&&window.matchMedia('(prefers-color-scheme: light)').matches)?'claro':'oscuro';r.setAttribute('data-tema',t);var ac=p.acento==='custom'?'personalizado':(p.acento||'azul');r.setAttribute('data-acento',ac);if(p.fuente)r.setAttribute('data-fuente',p.fuente);if(p.densidad)r.setAttribute('data-densidad',p.densidad);if(p.altoContraste)r.setAttribute('data-contraste','alto');if(p.reducirAnimaciones)r.setAttribute('data-movimiento','reducido');if(p.escalaPct){var pct=Math.max(85,Math.min(130,parseInt(p.escalaPct,10)||100));r.style.setProperty('--escala-interfaz',(pct/100).toFixed(2));}var col=p.colorPersonalizado||p.colorCustom;if(ac==='personalizado'&&col){r.style.setProperty('--color-primario',col);r.style.setProperty('--color-primario-hover',col);r.style.setProperty('--texto-destacado',col);}}catch(e){}})();
</script>
<link rel="stylesheet" href="assets/css/estilos.css">
</head>
<body class="acceso-cuerpo">
<main class="acceso-envoltorio">
  <section class="acceso-tarjeta">
    <div class="acceso-marca">
      <div class="acceso-logo"><i class="icono ico-controles"></i></div>
      <div>
        <h1 class="acceso-titulo">Control de Aula</h1>
        <p class="acceso-subtitulo">Luces, aire acondicionado y proyector del salón</p>
      </div>
    </div>

    <div id="accesoError" class="alerta alerta-error caja-flex alinear-centro separacion-2 texto-chico margen-abajo-3" role="alert" style="display:none!important;">
      <i class="icono ico-advertencia flex-fijo"></i>
      <div id="accesoErrorTxt"></div>
    </div>

    <form id="formularioAcceso" method="POST" action="login.php" class="acceso-formulario">
      <div class="campo-bloque">
        <label for="usuario" class="etiqueta-campo">Usuario o espacio</label>
        <div class="entrada-con-icono">
          <i class="icono ico-persona"></i>
          <input type="text" class="campo-texto" id="usuario" name="usuario" required autocomplete="username" autofocus>
        </div>
      </div>

      <div class="campo-bloque">
        <label for="password" class="etiqueta-campo">Contraseña</label>
        <div class="entrada-con-icono">
          <i class="icono ico-candado"></i>
          <input type="password" class="campo-texto campo-clave-con-ojo" id="password" name="password" required autocomplete="current-password">
          <button type="button" id="botonVerClave" class="boton-ojo-clave" aria-label="Mostrar u ocultar contraseña" title="Mostrar contraseña">
            <i id="iconoVerClave" class="icono ico-ojo"></i>
          </button>
        </div>
      </div>

      <button type="submit" id="botonIngresar" class="boton boton-primario boton-acceso-principal">
        <span>Ingresar</span>
        <i class="icono ico-ingresar"></i>
      </button>
    </form>

    <div class="acceso-descargas ocultar-en-apk" id="bloqueDescargasAcceso">
      <button type="button" id="botonInstalarPwa" class="boton boton-sutil ancho-100" style="display:none;">
        <i class="icono ico-mas-circulo"></i>
        <span>Instalar acceso rápido</span>
      </button>
      <a id="botonDescargarApk" href="/ControlAula.apk" download="ControlAula.apk" class="boton boton-sutil ancho-100">
        <i class="icono ico-telefono"></i>
        <span>Descargar App Android</span>
      </a>
    </div>
  </section>
</main>
<script>""" + ICONOS_SVG_JS + r"""
(function(){
if(window.AndroidApp){document.querySelectorAll('.ocultar-en-apk').forEach(el=>el.style.display='none');}
if('serviceWorker' in navigator){navigator.serviceWorker.register('/sw.js',{scope:'/'}).catch(()=>{});}
let eventoInstalacionPwa=null;const botonPwa=document.getElementById('botonInstalarPwa');
window.addEventListener('beforeinstallprompt',e=>{e.preventDefault();eventoInstalacionPwa=e;if(botonPwa)botonPwa.style.display='';});
window.addEventListener('appinstalled',()=>{eventoInstalacionPwa=null;if(botonPwa)botonPwa.style.display='none';});
if(botonPwa){botonPwa.addEventListener('click',async()=>{if(!eventoInstalacionPwa)return;eventoInstalacionPwa.prompt();await eventoInstalacionPwa.userChoice;eventoInstalacionPwa=null;botonPwa.style.display='none';});}
const formulario=document.getElementById('formularioAcceso'),cajaError=document.getElementById('accesoError'),textoError=document.getElementById('accesoErrorTxt'),botonEnviar=document.getElementById('botonIngresar');
const campoClave=document.getElementById('password'),botonVerClave=document.getElementById('botonVerClave'),iconoVerClave=document.getElementById('iconoVerClave');
if(botonVerClave&&campoClave){botonVerClave.addEventListener('click',()=>{const mostrar=campoClave.type==='password';campoClave.type=mostrar?'text':'password';botonVerClave.title=mostrar?'Ocultar contraseña':'Mostrar contraseña';if(iconoVerClave){iconoVerClave.removeAttribute('data-icono-listo');iconoVerClave.className='icono '+(mostrar?'ico-ojo-tachado':'ico-ojo');if(window.__dibujarIconos)window.__dibujarIconos(botonVerClave);}});}
const parametrosUrl=new URLSearchParams(location.search);
if(parametrosUrl.get('err')){textoError.textContent=parametrosUrl.get('err');cajaError.style.removeProperty('display');}
formulario.addEventListener('submit',async function(evento){
  evento.preventDefault();
  cajaError.setAttribute('style','display:none!important;');
  botonEnviar.disabled=true;
  try{
    const respuesta=await fetch('login.php',{method:'POST',headers:{'Content-Type':'application/json','Accept':'application/json'},body:JSON.stringify({usuario:document.getElementById('usuario').value.trim(),password:document.getElementById('password').value,client_ts:Math.floor(Date.now()/1000)})});
    const datos=await respuesta.json();
    if(datos&&datos.ok){location.href='index.php';return;}
    textoError.textContent=(datos&&datos.error)||'Credenciales incorrectas. Verifique usuario y contraseña.';
    cajaError.style.removeProperty('display');
  }catch(ex){
    textoError.textContent='No se pudo conectar con el módulo del aula.';
    cajaError.style.removeProperty('display');
  }finally{botonEnviar.disabled=false;}
});
})();
</script>
</body>
</html>
"""

# ---------------------------------------------------------------------------
# 4. CONSTRUCCION DEL HTML PRINCIPAL A PARTIR DE web_src/index.php
# ---------------------------------------------------------------------------
def construir_html_panel() -> str:
    """Lee la plantilla fuente del panel y verifica que no queden etiquetas PHP."""
    html = (CARPETA_WEB_FUENTE / "index.php").read_text(encoding="utf-8")
    assert "<?php" not in html and "?>" not in html, "Quedaron bloques PHP sin quitar en index.php"
    return html

# ---------------------------------------------------------------------------
# 5. ADAPTACION DE panel.js CON INICIO DE SESION LOCAL E ICONOS OFFLINE
# ---------------------------------------------------------------------------
def construir_js_panel() -> str:
    """
    Envuelve el codigo de web_src/assets/js/panel.js agregando:
      - El renderizador local de iconos SVG (ICONOS_SVG_JS).
      - El registro del Service Worker y boton de instalacion PWA.
      - La consulta inicial a /api/sesion.php para cargar rol, token CSRF y aula.
    """
    js_original = (CARPETA_WEB_FUENTE / "assets" / "js" / "panel.js").read_text(encoding="utf-8")
    indice_inicio = js_original.index("(function () {")
    indice_fin = js_original.rindex("})();")
    cuerpo_interno = js_original[indice_inicio + len("(function () {"):indice_fin]

    envoltorio_arranque = (
        ICONOS_SVG_JS
        + r"""
(function(){
  if (window.AndroidApp) {
    document.querySelectorAll('.ocultar-en-apk').forEach(el => { el.style.display = 'none'; });
  }
  // Registro del Service Worker para funcionamiento rapido e instalacion PWA
  if ('serviceWorker' in navigator) {
    navigator.serviceWorker.register('/sw.js', { scope: '/' }).catch(() => {});
  }
  let eventoInstalacionPwa = null;
  const botonesPwa = document.querySelectorAll('.boton-instalar-pwa, #botonInstalarPwa');
  window.addEventListener('beforeinstallprompt', (evento) => {
    evento.preventDefault();
    eventoInstalacionPwa = evento;
    botonesPwa.forEach(b => { b.style.display = ''; });
  });
  window.addEventListener('appinstalled', () => {
    eventoInstalacionPwa = null;
    botonesPwa.forEach(b => { b.style.display = 'none'; });
  });
  botonesPwa.forEach(botonPwa => {
    botonPwa.addEventListener('click', async () => {
      if (!eventoInstalacionPwa) return;
      eventoInstalacionPwa.prompt();
      await eventoInstalacionPwa.userChoice;
      eventoInstalacionPwa = null;
      botonesPwa.forEach(b => { b.style.display = 'none'; });
    });
  });
})();
(async function(){
  'use strict';
  try {
    // Consultar al ESP32 la sesion activa y sincronizar la hora del cliente
    const respuesta = await fetch('api/sesion.php?client_ts=' + Math.floor(Date.now()/1000), {
      headers: { 'Accept': 'application/json' },
      cache: 'no-store'
    });
    if (respuesta.status === 401) {
      window.location.href = 'login.php';
      return;
    }
    const sesion = await respuesta.json();
    if (!sesion || !sesion.ok) {
      window.location.href = 'login.php';
      return;
    }
    // Inyectar metadatos de sesion en las etiquetas <meta> del documento
    const asignarMeta = (nombre, valor) => {
      const elemento = document.querySelector('meta[name="' + nombre + '"]');
      if (elemento) elemento.setAttribute('content', String(valor ?? ''));
    };
    asignarMeta('token-csrf', sesion.csrf_token || '');
    asignarMeta('rol-usuario', sesion.rol || 'aula');
    asignarMeta('id-usuario', sesion.usuario_id || 1);
    asignarMeta('id-aula-usuario', sesion.aula_id || 1);
    window.ROL_USUARIO = sesion.rol || 'aula';
    window.AULA_SESION_ID = sesion.aula_id || 1;
    window.PREFS_SERVIDOR_DB = sesion.preferencias || null;

    // Mostrar elementos exclusivos de administrador o de cuenta fija de aula
    const esAdminSesion = (sesion.rol === 'admin');
    document.documentElement.setAttribute('data-rol', esAdminSesion ? 'admin' : 'aula');
    if (esAdminSesion) {
      document.querySelectorAll('.solo-admin').forEach(el => { el.style.display = ''; });
      document.querySelectorAll('.solo-aula').forEach(el => { el.remove(); });
    } else {
      document.querySelectorAll('.solo-admin').forEach(el => { el.remove(); });
      document.querySelectorAll('.solo-aula').forEach(el => { el.style.display = ''; });
      const nombreLimpio = (sesion.aula_nombre || 'Aula 101').replace(/\s*-\s*General/i, '').trim();
      document.querySelectorAll('.texto-aula-fija').forEach(el => { el.textContent = nombreLimpio; });
    }
    // Completar datos de cuenta en barra lateral y ajustes
    const nombreMostrar = sesion.nombre_completo || sesion.usuario || '';
    document.querySelectorAll('.texto-usuario-sesion').forEach(el => { el.textContent = nombreMostrar; });
    const perfilUsr = document.getElementById('perfilUsuarioTxt');
    if (perfilUsr) perfilUsr.textContent = sesion.usuario || '';
    const perfilRol = document.getElementById('perfilRolTxt');
    if (perfilRol) perfilRol.textContent = esAdminSesion ? 'Administrador General' : 'Cuenta de Espacio';
    const perfilInsignia = document.getElementById('perfilRolInsignia');
    if (perfilInsignia) perfilInsignia.textContent = esAdminSesion ? 'Admin' : 'Aula';
    const perfilNombre = document.getElementById('campoPerfilNombre');
    if (perfilNombre) perfilNombre.value = nombreMostrar;
    if (window.__dibujarIconos) window.__dibujarIconos(document);
  } catch (error) {
    console.error('Error iniciando sesion local:', error);
    return;
  }
"""
        + cuerpo_interno
        + "\n})();\n"
    )
    return envoltorio_arranque

# ---------------------------------------------------------------------------
# 6. MINIFICADORES SEGUROS Y CONVERSION A ARREGLOS C++ EN MEMORIA PROGMEM
# ---------------------------------------------------------------------------
def minificar_css(codigo_css: str) -> str:
    """Elimina comentarios y espacios redundantes del CSS sin romper calc()."""
    codigo_css = re.sub(r"/\*.*?\*/", "", codigo_css, flags=re.S)
    codigo_css = re.sub(r"\s+", " ", codigo_css)
    codigo_css = re.sub(r"\s*([{}:;,>~])\s*", r"\1", codigo_css)
    codigo_css = codigo_css.replace(";}", "}")
    return codigo_css.strip()

def minificar_html(codigo_html: str) -> str:
    """Quita comentarios HTML y lineas vacias manteniendo la estructura valida."""
    codigo_html = re.sub(r"<!--.*?-->", "", codigo_html, flags=re.S)
    lineas = [linea.strip() for linea in codigo_html.splitlines() if linea.strip()]
    return "\n".join(lineas)

def convertir_a_arreglo_c(nombre: str, datos: bytes, comprimir: bool = True):
    """
    Convierte un bloque de bytes (opcionalmente comprimido con GZIP nivel 9)
    en una constante C++ alojada en memoria Flash (PROGMEM) del ESP32.
    """
    contenido_final = gzip.compress(datos, compresslevel=9) if comprimir else datos
    hexadecimales = [f"0x{b:02x}" for b in contenido_final]
    filas = []
    for i in range(0, len(hexadecimales), 16):
        filas.append("  " + ", ".join(hexadecimales[i:i + 16]))
    cuerpo = ",\n".join(filas)
    etiqueta = "GZIP" if comprimir else "SIN_COMPRIMIR"
    bloque = (
        f"// Original: {len(datos)} bytes | {etiqueta}: {len(contenido_final)} bytes "
        f"({100.0 * len(contenido_final) / max(1, len(datos)):.1f}%)\n"
        f"const uint32_t {nombre}_TAM = {len(contenido_final)};\n"
        f"const uint8_t {nombre}[] PROGMEM = {{\n{cuerpo}\n}};\n"
    )
    return bloque, len(datos), len(contenido_final)

# Codigo del Service Worker para cachear recursos estaticos en el navegador (PWA)
CODIGO_SW_JS = r"""const NOMBRE_CACHE='control-aula-esp32-v20';
const RECURSOS_ESTATICOS=['/assets/css/estilos.css','/assets/js/panel.js','/assets/icons/icon-192.png','/assets/icons/icon-512.png','/assets/icons/icon.svg','/manifest.json'];
self.addEventListener('install',e=>{e.waitUntil(caches.open(NOMBRE_CACHE).then(c=>c.addAll(RECURSOS_ESTATICOS)).catch(()=>{}));self.skipWaiting();});
self.addEventListener('activate',e=>{e.waitUntil(caches.keys().then(ks=>Promise.all(ks.filter(k=>k!==NOMBRE_CACHE).map(k=>caches.delete(k)))));self.clients.claim();});
self.addEventListener('fetch',e=>{
  const solicitud=e.request;
  if(solicitud.method!=='GET')return;
  const url=new URL(solicitud.url);
  if(url.origin!==self.location.origin)return;
  if(url.pathname.startsWith('/api/')||url.pathname==='/login.php'||url.pathname==='/logout.php'||url.pathname==='/index.php'||url.pathname==='/')return;
  e.respondWith(fetch(solicitud).then(r=>{if(r&&r.ok){const copia=r.clone();caches.open(NOMBRE_CACHE).then(c=>c.put(solicitud,copia));}return r;}).catch(()=>caches.match(solicitud)));
});
"""

# ---------------------------------------------------------------------------
# 7. FUNCION PRINCIPAL DE EMPAQUETADO
# ---------------------------------------------------------------------------
def principal():
    """Compila todos los recursos web y escribe control_aula/web_assets.h."""
    estilos_originales = (CARPETA_WEB_FUENTE / "assets" / "css" / "estilos.css").read_text(encoding="utf-8")
    css_completo = minificar_css(ESTILOS_BASE_OFFLINE + "\n" + estilos_originales).encode("utf-8")
    html_panel = minificar_html(construir_html_panel()).encode("utf-8")
    html_acceso = minificar_html(HTML_LOGIN).encode("utf-8")
    js_panel = construir_js_panel().encode("utf-8")
    js_sw = CODIGO_SW_JS.encode("utf-8")
    icono_svg = (CARPETA_WEB_FUENTE / "assets" / "icons" / "icon.svg").read_text(encoding="utf-8").strip().encode("utf-8")
    icono_192 = (CARPETA_WEB_FUENTE / "assets" / "icons" / "icon-192.png").read_bytes()
    icono_512 = (CARPETA_WEB_FUENTE / "assets" / "icons" / "icon-512.png").read_bytes()
    ruta_apk = CARPETA_BASE.parent / "app_android" / "ControlAula.apk"
    bytes_apk = ruta_apk.read_bytes()

    manifiesto_json = (
        '{"id":"control-aula-esp32","name":"Control de Aula","short_name":"Control Aula",'
        '"description":"Control remoto local de iluminación, aire acondicionado y proyector desde el ESP32.",'
        '"lang":"es-AR","start_url":"/index.php","scope":"/","display":"standalone",'
        '"background_color":"#f8f9fa","theme_color":"#0d6efd",'
        '"icons":['
        '{"src":"/assets/icons/icon-192.png","sizes":"192x192","type":"image/png","purpose":"any"},'
        '{"src":"/assets/icons/icon-192.png","sizes":"192x192","type":"image/png","purpose":"maskable"},'
        '{"src":"/assets/icons/icon-512.png","sizes":"512x512","type":"image/png","purpose":"any"},'
        '{"src":"/assets/icons/icon-512.png","sizes":"512x512","type":"image/png","purpose":"maskable"},'
        '{"src":"/assets/icons/icon.svg","sizes":"any","type":"image/svg+xml","purpose":"any"}'
        ']}'
    ).encode("utf-8")

    recursos = [
        ("RECURSO_INDEX_HTML_GZ", html_panel, True),
        ("RECURSO_LOGIN_HTML_GZ", html_acceso, True),
        ("RECURSO_ESTILOS_CSS_GZ", css_completo, True),
        ("RECURSO_PANEL_JS_GZ", js_panel, True),
        ("RECURSO_SW_JS_GZ", js_sw, True),
        ("RECURSO_ICONO_SVG_GZ", icono_svg, True),
        ("RECURSO_MANIFIESTO_JSON_GZ", manifiesto_json, True),
        ("RECURSO_ICONO_192_PNG", icono_192, False),
        ("RECURSO_ICONO_512_PNG", icono_512, False),
        ("RECURSO_APP_APK", bytes_apk, False),
    ]

    bloques = [
        "#ifndef WEB_ASSETS_H",
        "#define WEB_ASSETS_H",
        "#include <Arduino.h>",
        "#include <pgmspace.h>",
        "// Archivo generado automaticamente por generar_web_assets.py",
        "// Contiene la aplicacion web completa, iconos PWA y APK Android en Flash (PROGMEM).",
        "",
    ]

    total_original = 0
    total_salida = 0
    for nombre, datos_crudos, comp in recursos:
        bloque, tam_orig, tam_final = convertir_a_arreglo_c(nombre, datos_crudos, comprimir=comp)
        bloques.append(bloque)
        total_original += tam_orig
        total_salida += tam_final
        modo = "gzip" if comp else "raw "
        print(f"  {nombre:28s}: {tam_orig:6d} B -> {tam_final:6d} B ({modo})")

    bloques.append("#endif // WEB_ASSETS_H\n")
    ARCHIVO_CABECERA_SALIDA.write_text("\n".join(bloques), encoding="utf-8")
    print(f"\nTOTAL RECURSOS WEB: {total_original:,} B -> {total_salida:,} B ({total_salida / 1024:.1f} KB en Flash PROGMEM)")
    print(f"Archivo generado: {ARCHIVO_CABECERA_SALIDA}")

if __name__ == "__main__":
    principal()
