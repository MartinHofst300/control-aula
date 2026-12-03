<!DOCTYPE html>
<!-- =========================================================================
     PLANTILLA FUENTE DEL PANEL PRINCIPAL - CONTROL DE AULA (ESP32 AUTONOMO)
     Este archivo es la fuente HTML que el script generar_web_assets.py
     comprime con GZIP y guarda dentro de la memoria Flash del ESP32
     (archivo control_aula/web_assets.h).
     La sesion activa y los permisos (administrador o cuenta de aula) se
     cargan dinamicamente desde /api/sesion.php al abrir la pagina.
     ========================================================================= -->
<html lang="es" data-tema="claro" data-acento="azul" data-fuente="sans" data-densidad="comoda" data-contraste="normal" data-movimiento="normal">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, viewport-fit=cover">
    <meta name="theme-color" content="#0d6efd">
    <meta name="mobile-web-app-capable" content="yes">
    <meta name="apple-mobile-web-app-capable" content="yes">
    <meta name="apple-mobile-web-app-status-bar-style" content="default">
    <meta name="apple-mobile-web-app-title" content="Control Aula">

    <!-- Manifiesto e iconos locales para instalacion como aplicacion web (PWA) -->
    <link rel="manifest" href="manifest.json">
    <link rel="icon" type="image/svg+xml" href="assets/icons/icon.svg">
    <link rel="apple-touch-icon" href="assets/icons/icon-192.png">

    <!-- Metadatos de sesion completados al iniciar por /api/sesion.php -->
    <meta name="token-csrf" content="">
    <meta name="rol-usuario" content="aula">
    <meta name="id-usuario" content="0">
    <meta name="id-aula-usuario" content="1">

    <title>Panel de Control | Control de Aula</title>

    <!-- Script temprano: aplica tema, color y escala guardados antes de pintar la pantalla -->
    <script>
        window.PREFS_SERVIDOR_DB = null;
        window.AULA_SESION_ID = 1;
        window.ROL_USUARIO = "aula";
        (function () {
            try {
                var prefsLocal = JSON.parse(localStorage.getItem('control_aula_prefs_v3') || localStorage.getItem('control_aula_prefs_bs5') || '{}');
                var raiz = document.documentElement;
                var tema = prefsLocal.tema || 'claro';
                if (tema === 'auto') {
                    tema = (window.matchMedia && window.matchMedia('(prefers-color-scheme: light)').matches) ? 'claro' : 'oscuro';
                }
                raiz.setAttribute('data-tema', tema);
                raiz.setAttribute('data-acento', prefsLocal.acento || 'azul');
                if (prefsLocal.fuente) raiz.setAttribute('data-fuente', prefsLocal.fuente);
                if (prefsLocal.densidad) raiz.setAttribute('data-densidad', prefsLocal.densidad);
                if (prefsLocal.altoContraste) raiz.setAttribute('data-contraste', 'alto');
                if (prefsLocal.reducirAnimaciones) raiz.setAttribute('data-movimiento', 'reducido');
                if (prefsLocal.escalaPct) {
                    var porcentaje = Math.max(85, Math.min(130, parseInt(prefsLocal.escalaPct, 10) || 100));
                    raiz.style.setProperty('--escala-interfaz', (porcentaje / 100).toFixed(2));
                }
                if (prefsLocal.acento === 'personalizado' && prefsLocal.colorPersonalizado) {
                    raiz.style.setProperty('--color-primario', prefsLocal.colorPersonalizado);
                    raiz.style.setProperty('--color-primario-hover', prefsLocal.colorPersonalizado);
                    raiz.style.setProperty('--texto-destacado', prefsLocal.colorPersonalizado);
                }
            } catch (e) {}
        })();
    </script>

    <!-- Hoja de estilos local comprimida en el ESP32 -->
    <link rel="stylesheet" href="assets/css/estilos.css">
</head>
<body class="fondo-pagina">
    <div class="contenedor relleno-y-3 panel-contenedor">

        <!-- ===================================================================
             1. CABECERA PRINCIPAL (MARCA, ESPACIO, CONEXION Y ACCIONES)
             =================================================================== -->
        <header class="fondo-superficie borde redondeado-3 sombra-chica relleno-x-3 relleno-y-2 margen-abajo-3 cabecera-principal">
            <div class="marca-titulo caja-flex alinear-centro separacion-2">
                <div class="marca-icono fondo-primario texto-blanco redondeado-2 caja-flex alinear-centro justificar-centro">
                    <i class="icono ico-red-local tam-5"></i>
                </div>
                <div class="marca-info">
                    <h1 class="titulo-5 peso-negrita margen-abajo-0">Control de Aula</h1>
                    <span class="texto-secundario texto-chico">Climatización, Iluminación y Proyección</span>
                </div>
            </div>

            <div class="cabecera-acciones caja-flex alinear-centro flex-envolver separacion-2">
                <!-- Selector dinamico de espacio (solo visible para administradores) -->
                <div id="selectorAulaContenedor" class="selector-aula-contenedor grupo-entrada grupo-entrada-chico" style="width:auto;display:none;">
                    <label class="texto-grupo-entrada peso-semi" for="selectorAulaCabecera">
                        <i class="icono ico-puerta margen-der-1 texto-primario"></i>Espacio:
                    </label>
                    <select id="selectorAulaCabecera" class="campo-selector selector-chico selector-aula">
                        <option value="1">Cargando espacios...</option>
                    </select>
                </div>

                <!-- Etiqueta fija del salon asignado (solo visible para cuentas de aula) -->
                <div id="insigniaEspacioFijo" class="insignia-espacio-fijo insignia insignia-clara borde relleno-x-3 relleno-y-2 alinear-centro separacion-2" style="display:none;" title="Espacio físico asignado a esta terminal">
                    <i id="iconoEspacioFijo" class="icono ico-casa texto-primario"></i>
                    <span id="nombreEspacioFijo" class="peso-semi">Aula 101</span>
                </div>

                <!-- Indicador de estado de conexion con el microcontrolador ESP32 -->
                <div id="insigniaConexion" class="insignia-conexion sin-conexion">
                    <span class="pulso-punto"></span>
                    <span id="textoConexion">DESCONECTADO</span>
                </div>

                <!-- Boton para instalar como aplicacion web (PWA) si el navegador lo permite -->
                <button type="button" id="botonInstalarPwa" class="boton boton-exito boton-chico relleno-x-3 peso-medio" style="display:none;" title="Instalar como aplicación">
                    <i class="icono ico-mas-circulo"></i>
                    <span>Instalar App</span>
                </button>

                <!-- Enlace para descargar la aplicacion Android directamente desde el ESP32 -->
                <a id="botonDescargarApk" href="/ControlAula.apk" download="ControlAula.apk" class="boton boton-borde-exito boton-chico relleno-x-3 peso-medio" title="Descargar aplicación Android (.apk)">
                    <i class="icono ico-red-local"></i>
                    <span>App Android</span>
                </a>

                <!-- Boton para abrir la ventana de configuracion de apariencia y perfil -->
                <button type="button" id="botonAbrirConfig" class="boton boton-borde-primario boton-chico relleno-x-3 peso-medio boton-config-cabecera" title="Centro de Configuración y Perfil">
                    <i class="icono ico-engranaje"></i>
                    <span>Configuración</span>
                </button>

                <!-- Cierre de sesion en el ESP32 -->
                <a href="logout.php" class="boton boton-borde-peligro boton-chico relleno-x-3 peso-medio" title="Cerrar sesión">
                    <i class="icono ico-salir"></i>
                    <span>Salir</span>
                </a>
            </div>
        </header>

        <!-- ===================================================================
             2. BARRA DE ESCENAS RAPIDAS DEL AULA (1 CLIC)
             Permite disparar secuencias combinadas de luces, aire y proyector.
             =================================================================== -->
        <section class="escenas-seccion margen-abajo-3" aria-label="Escenas rápidas del aula">
            <span id="avisoEscenas" class="escenas-aviso insignia insignia-exito margen-abajo-2" style="display:none;"></span>
            <div class="barra-escenas">
                <button type="button" class="boton-escena tarjeta sombra-chica" data-escena="modo_proyeccion">
                    <div class="escena-icono texto-primario">
                        <i class="icono ico-pelicula tam-5"></i>
                    </div>
                    <div class="escena-info">
                        <strong>Modo Proyección</strong>
                        <span>Apaga las luces del aula y enciende el proyector</span>
                    </div>
                </button>

                <button type="button" class="boton-escena tarjeta sombra-chica" data-escena="iniciar_clase">
                    <div class="escena-icono texto-exito">
                        <i class="icono ico-pizarra tam-5"></i>
                    </div>
                    <div class="escena-info">
                        <strong>Iniciar Clase</strong>
                        <span id="descIniciarClase">Enciende luces y aire en 24°C (Frío)</span>
                    </div>
                </button>

                <button type="button" class="boton-escena boton-escena-peligro tarjeta sombra-chica" data-escena="cerrar_aula">
                    <div class="escena-icono texto-peligro">
                        <i class="icono ico-encendido tam-5"></i>
                    </div>
                    <div class="escena-info">
                        <strong>Cerrar Aula (Apagar Todo)</strong>
                        <span>Apaga luces, aire acondicionado y proyector</span>
                    </div>
                </button>
            </div>
        </section>

        <!-- ===================================================================
             3. GRILLA DE CONTROLES PRINCIPALES DEL AULA
             =================================================================== -->
        <main class="grilla-controles">

            <!-- TARJETA 1: CONTROL DE AIRE ACONDICIONADO (EMISION INFRARROJA) -->
            <article class="tarjeta-control tarjeta sombra-chica">
                <div class="control-cabecera">
                    <div class="control-icono-titulo">
                        <div class="icono-dispositivo" id="iconoAire">
                            <i class="icono ico-viento tam-4"></i>
                        </div>
                        <div class="control-textos">
                            <div class="caja-flex alinear-centro separacion-2 flex-envolver">
                                <h2 class="titulo-6 peso-negrita margen-abajo-0">Aire Acondicionado</h2>
                                <span class="etiqueta-equipo etiqueta-equipo-aire insignia redondeado-pildora" id="etiquetaEquipoAire" title="Equipo compatible Star Series (protocolo Coolix 24 bits)">
                                    <i class="icono ico-copo-nieve"></i>
                                    <span id="textoEquipoAire">Star Series · Coolix</span>
                                </span>
                            </div>
                            <p class="margen-abajo-0 texto-secundario texto-chico">Control remoto inteligente de climatización</p>
                            <span id="colaAireInfo" class="texto-primario peso-semi" style="display:none; font-size:11px; margin-top:2px;"></span>
                        </div>
                    </div>
                    <span id="pastillaAire" class="estado-pastilla apagado">APAGADO</span>
                </div>

                <!-- Botones principales de encendido y apagado del aire -->
                <div class="control-botones">
                    <button type="button" id="botonAireEncender" class="boton boton-primario boton-grande">
                        <i class="icono ico-encendido"></i>
                        <span>Encender Aire</span>
                    </button>
                    <button type="button" id="botonAireApagar" class="boton boton-peligro boton-grande">
                        <i class="icono ico-detener"></i>
                        <span>Apagar Aire</span>
                    </button>
                </div>
            </article>

            <!-- TARJETA 2: CONTROL DE ILUMINACION DEL AULA (MODULO RELE GPIO 26) -->
            <article class="tarjeta-control tarjeta sombra-chica">
                <div class="control-cabecera">
                    <div class="control-icono-titulo">
                        <div class="icono-dispositivo" id="iconoLuces">
                            <i class="icono ico-lampara tam-4"></i>
                        </div>
                        <div class="control-textos">
                            <h2 class="titulo-6 peso-negrita margen-abajo-0">Iluminación</h2>
                            <p class="margen-abajo-0 texto-secundario texto-chico">Circuito general de luminarias del aula</p>
                        </div>
                    </div>
                    <span id="pastillaLuces" class="estado-pastilla apagado">APAGADAS</span>
                </div>

                <div class="control-botones">
                    <button type="button" id="botonLucesEncender" class="boton boton-exito boton-grande">
                        <i class="icono ico-lampara-llena"></i>
                        <span>Encender Luces</span>
                    </button>
                    <button type="button" id="botonLucesApagar" class="boton boton-peligro boton-grande">
                        <i class="icono ico-lampara-apagada"></i>
                        <span>Apagar Luces</span>
                    </button>
                </div>
            </article>

            <!-- TARJETA 3: CONTROL DE PROYECTOR MULTIMEDIA (PROTOCOLO EPSON NEC) -->
            <article class="tarjeta-control tarjeta-proyector-destacada tarjeta sombra-chica">
                <div class="control-cabecera">
                    <div class="control-icono-titulo">
                        <div class="icono-dispositivo" id="iconoProyector">
                            <i class="icono ico-proyector tam-4"></i>
                        </div>
                        <div class="control-textos">
                            <div class="caja-flex alinear-centro separacion-2 flex-envolver">
                                <h2 class="titulo-6 peso-negrita margen-abajo-0">Proyector Multimedia</h2>
                            </div>
                            <p class="margen-abajo-0 texto-secundario texto-chico">Alimentación, fuente de video y funciones de clase</p>
                            <span id="colaProyectorInfo" class="texto-primario peso-semi" style="display:none; font-size:11px; margin-top:2px;"></span>
                        </div>
                    </div>
                    <span id="pastillaProyector" class="estado-pastilla apagado">APAGADO</span>
                </div>

                <!-- Encendido y apagado (apagado usa doble pulso automatico de Epson) -->
                <div class="control-botones">
                    <button type="button" id="botonProyectorEncender" class="boton boton-primario boton-grande">
                        <i class="icono ico-encendido"></i>
                        <span>Encender</span>
                    </button>
                    <button type="button" id="botonProyectorApagar" class="boton boton-peligro boton-grande">
                        <i class="icono ico-detener"></i>
                        <span>Apagar</span>
                    </button>
                </div>

                <!-- Selector de fuente de video de entrada -->
                <div class="subbloque-control">
                    <div class="subbloque-etiqueta">
                        <span>Fuente de Entrada de Video</span>
                        <span id="etiquetaProyFuente" class="insignia insignia-secundaria">HDMI 1</span>
                    </div>
                    <div class="grilla-botones-opciones columnas-3">
                        <button type="button" class="boton-opcion-control activo" data-proy-fuente="hdmi1">
                            <i class="icono ico-hdmi"></i>
                            <span>HDMI 1</span>
                        </button>
                        <button type="button" class="boton-opcion-control" data-proy-fuente="hdmi2">
                            <i class="icono ico-hdmi"></i>
                            <span>HDMI 2</span>
                        </button>
                        <button type="button" class="boton-opcion-control" data-proy-fuente="vga">
                            <i class="icono ico-monitor"></i>
                            <span>VGA</span>
                        </button>
                    </div>
                </div>

                <!-- Funciones rapidas para el docente: congelar imagen y pantalla en negro -->
                <div class="subbloque-control">
                    <div class="subbloque-etiqueta">
                        <span>Funciones de Clase</span>
                    </div>
                    <div class="control-botones">
                        <button type="button" id="botonProyCongelar" class="boton-opcion-control" title="Congelar imagen proyectada mientras se usa la computadora">
                            <i class="icono ico-pausa"></i>
                            <span>Congelar Imagen</span>
                        </button>
                        <button type="button" id="botonProySilenciarPantalla" class="boton-opcion-control" title="Ocultar pantalla temporalmente sin apagar la lámpara">
                            <i class="icono ico-ojo-tachado"></i>
                            <span>Pantalla en Negro</span>
                        </button>
                    </div>
                </div>

                <!-- Control ergonomico de audio del proyector -->
                <div class="subbloque-control">
                    <div class="subbloque-etiqueta">
                        <span>Audio del Proyector</span>
                        <span id="textoVolumenProy" class="insignia insignia-primaria">50%</span>
                    </div>

                    <div class="proyector-volumen-fila">
                        <button type="button" id="botonProyVolSilencio" class="boton-vol-silencio" title="Silenciar audio" aria-label="Silenciar audio">
                            <i class="icono ico-volumen-alto icono-parlante"></i>
                            <i class="icono ico-volumen-silencio icono-parlante-silencio" style="display:none;"></i>
                        </button>

                        <button type="button" id="botonProyVolMenos" class="boton-vol-paso" title="Bajar volumen (-5%)" aria-label="Bajar volumen">&minus;</button>

                        <div class="deslizador-volumen-contenedor">
                            <input type="range" id="deslizadorProyVol" class="barra-rango deslizador-rango deslizador-volumen" min="0" max="100" step="5" value="50" aria-label="Barra de volumen del proyector">
                        </div>

                        <button type="button" id="botonProyVolMas" class="boton-vol-paso" title="Subir volumen (+5%)" aria-label="Subir volumen">&#43;</button>
                    </div>

                    <!-- Accesos directos de volumen -->
                    <div class="proyector-volumen-niveles">
                        <button type="button" class="boton-vol-nivel" data-vol="25">25%</button>
                        <button type="button" class="boton-vol-nivel" data-vol="50">50%</button>
                        <button type="button" class="boton-vol-nivel" data-vol="100">100%</button>
                    </div>
                </div>
            </article>
        </main>

        <!-- ===================================================================
             3B. CONTROL POR MOVIMIENTO DEL CELULAR (SENSOR ACELEROMETRO)
             Utiliza la API DeviceMotionEvent del telefono para leer en tiempo
             real los ejes X, Y, Z y disparar una accion del aula al agitar o
             inclinar el dispositivo (modo inclinacion evita conflictos con la
             linterna por sacudida de equipos Motorola).
             =================================================================== -->
        <section class="tarjeta-control tarjeta sombra-chica margen-abajo-3 tarjeta-acelerometro" aria-label="Control por movimiento con acelerómetro">
            <div class="control-cabecera">
                <div class="control-icono-titulo">
                    <div class="icono-dispositivo" id="iconoAcelerometro">
                        <i class="icono ico-telefono tam-4"></i>
                    </div>
                    <div class="control-textos">
                        <div class="caja-flex alinear-centro separacion-2 flex-envolver">
                            <h2 class="titulo-6 peso-negrita margen-abajo-0">Control por Movimiento (Acelerómetro)</h2>
                            <span class="etiqueta-equipo etiqueta-equipo-aire insignia redondeado-pildora">
                                <i class="icono ico-controles"></i>
                                <span>Sensor Móvil</span>
                            </span>
                        </div>
                        <p class="margen-abajo-0 texto-secundario texto-chico">Agitá o incliná el celular para operar el aula sin tocar la pantalla</p>
                    </div>
                </div>
                <span id="pastillaAcelerometro" class="estado-pastilla apagado">INACTIVO</span>
            </div>

            <div class="acel-controles-fila">
                <button type="button" id="botonToggleAcelerometro" class="boton boton-primario boton-chico relleno-x-3 peso-semi">
                    <i class="icono ico-encendido"></i>
                    <span id="textoBotonAcelerometro">Activar Acelerómetro</span>
                </button>

                <div class="campo-grupo">
                    <label for="selectorGestoAcel" class="etiqueta-campo">Gesto</label>
                    <select id="selectorGestoAcel" class="campo-selector selector-chico">
                        <option value="inclinacion" selected>Inclinar de costado (ideal Motorola)</option>
                        <option value="sacudida">Agitar celular (sacudida)</option>
                    </select>
                </div>

                <div class="campo-grupo">
                    <label for="selectorAccionAcel" class="etiqueta-campo">Acción en el aula</label>
                    <select id="selectorAccionAcel" class="campo-selector selector-chico">
                        <option value="alternar_luces" selected>Encender / Apagar Luces</option>
                        <option value="modo_proyeccion">Activar Modo Proyección</option>
                        <option value="cerrar_aula">Cerrar Aula (Apagar Todo)</option>
                    </select>
                </div>

                <div class="campo-grupo">
                    <label for="selectorSensibilidadAcel" class="etiqueta-campo">Sensibilidad</label>
                    <select id="selectorSensibilidadAcel" class="campo-selector selector-chico">
                        <option value="suave">Suave</option>
                        <option value="normal" selected>Normal</option>
                        <option value="fuerte">Fuerte</option>
                    </select>
                </div>
            </div>

            <!-- Lecturas en tiempo real de los 3 ejes del sensor (m/s2) -->
            <div class="lecturas-acelerometro">
                <div class="lectura-eje"><span>Eje X</span><strong id="acelEjeX">0.0</strong></div>
                <div class="lectura-eje"><span>Eje Y</span><strong id="acelEjeY">0.0</strong></div>
                <div class="lectura-eje"><span>Eje Z</span><strong id="acelEjeZ">0.0</strong></div>
                <div class="lectura-eje"><span>Fuerza</span><strong id="acelFuerza">0.0 m/s²</strong></div>
            </div>

            <div class="barra-medidor-acel" aria-label="Nivel de movimiento detectado">
                <div id="barraNivelAcel" class="barra-medidor-relleno" style="width:0%;"></div>
            </div>

            <div id="avisoAcelerometro" class="texto-chico texto-secundario">
                Activá el sensor en tu celular para ver los ejes en vivo y controlar el aula por movimiento.
            </div>
        </section>

        <!-- ===================================================================
             4. PANEL DE ADMINISTRACION (VISIBLE UNICAMENTE PARA ROL ADMIN)
             Incluye tablero multi-aula, tipos de espacio, horarios automaticos,
             gestion de administradores y registro de eventos exportable a CSV.
             =================================================================== -->
        <div class="contenedor-panel-admin" id="contenedorPanelAdmin" style="display:none;">
            <div class="cabecera-desplegable-admin tarjeta sombra-chica" id="botonAlternarPanelAdmin" role="button" tabindex="0" aria-expanded="true">
                <div class="titulo-desplegable-admin">
                    <i class="icono ico-escudo-tilde texto-primario tam-5"></i>
                    <span>Panel de Administración</span>
                </div>
                <span class="boton boton-borde-secundario boton-chico" id="textoAlternarAdmin">Ocultar herramientas</span>
            </div>

            <section id="contenedorAdminTecnico" class="seccion-pestanas">
                <nav class="navegacion-pestanas-barra navegacion navegacion-pestanas margen-abajo-3" aria-label="Pestañas de administración">
                    <button type="button" class="boton-pestana enlace-pestana activo" data-destino="pestana-aulas">
                        <i class="icono ico-edificio"></i>
                        <span>Gestión de Aulas</span>
                    </button>
                    <button type="button" class="boton-pestana enlace-pestana" data-destino="pestana-horarios">
                        <i class="icono ico-historial"></i>
                        <span>Horarios Automáticos</span>
                    </button>
                    <button type="button" class="boton-pestana enlace-pestana" data-destino="pestana-usuarios">
                        <i class="icono ico-credencial"></i>
                        <span>Administradores</span>
                    </button>
                    <button type="button" class="boton-pestana enlace-pestana" data-destino="pestana-registro">
                        <i class="icono ico-registro"></i>
                        <span>Registro de Eventos</span>
                    </button>
                </nav>

                <!-- PESTANA 1: RESUMEN, TABLERO MULTI-AULA, TIPOS Y CATALOGO -->
                <div id="pestana-aulas" class="contenido-pestana activo">
                    <!-- Indicadores numericos rapidos de la institucion -->
                    <div class="grilla-resumen margen-abajo-3" id="resumenColegio">
                        <div class="tarjeta-resumen tarjeta sombra-chica" data-filtro-resumen="en-linea" role="button" title="Filtrar espacios conectados">
                            <div class="resumen-icono resumen-verde"><i class="icono ico-wifi"></i></div>
                            <div class="resumen-info">
                                <span class="resumen-etiqueta">Espacios Conectados</span>
                                <strong class="resumen-valor" id="resumenEnLinea">0 / 0</strong>
                            </div>
                        </div>
                        <div class="tarjeta-resumen tarjeta sombra-chica" data-filtro-resumen="encendidos" role="button" title="Filtrar espacios con luces encendidas">
                            <div class="resumen-icono resumen-amarillo"><i class="icono ico-lampara-llena"></i></div>
                            <div class="resumen-info">
                                <span class="resumen-etiqueta">Luces Encendidas</span>
                                <strong class="resumen-valor" id="resumenLuces">0</strong>
                            </div>
                        </div>
                        <div class="tarjeta-resumen tarjeta sombra-chica" data-filtro-resumen="encendidos" role="button" title="Filtrar espacios con aire encendido">
                            <div class="resumen-icono resumen-celeste"><i class="icono ico-viento"></i></div>
                            <div class="resumen-info">
                                <span class="resumen-etiqueta">Aires Encendidos</span>
                                <strong class="resumen-valor" id="resumenAires">0</strong>
                            </div>
                        </div>
                        <div class="tarjeta-resumen tarjeta sombra-chica" data-filtro-resumen="encendidos" role="button" title="Filtrar espacios con proyector encendido">
                            <div class="resumen-icono resumen-azul"><i class="icono ico-proyector-lleno"></i></div>
                            <div class="resumen-info">
                                <span class="resumen-etiqueta">Proyectores Activos</span>
                                <strong class="resumen-valor" id="resumenProyectores">0</strong>
                            </div>
                        </div>
                    </div>

                    <!-- Tablero multi-aula en vivo con apagado selectivo global -->
                    <div class="tarjeta-seccion tarjeta sombra-chica">
                        <div class="seccion-encabezado caja-flex justificar-extremos alinear-centro flex-envolver separacion-2">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Tablero Central Multi-Aula en Tiempo Real</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Monitoreo y control simultáneo de todos los espacios de la institución.</p>
                            </div>
                            <div class="caja-flex flex-envolver separacion-2">
                                <button type="button" class="boton boton-borde-advertencia boton-chico peso-medio boton-apagar-servicio" data-servicio="luces" title="Apagar luces en todas las aulas activas">
                                    <i class="icono ico-lampara-apagada"></i>
                                    <span>Apagar Luces</span>
                                </button>
                                <button type="button" class="boton boton-borde-info boton-chico peso-medio boton-apagar-servicio" data-servicio="aire" title="Apagar aires acondicionados en todas las aulas activas">
                                    <i class="icono ico-viento"></i>
                                    <span>Apagar Aires</span>
                                </button>
                                <button type="button" class="boton boton-borde-secundario boton-chico peso-medio boton-apagar-servicio" data-servicio="proyector" title="Apagar proyectores en todas las aulas activas">
                                    <i class="icono ico-proyector"></i>
                                    <span>Apagar Proyectores</span>
                                </button>
                                <button type="button" id="botonApagarTodasAulas" class="boton boton-peligro boton-chico peso-semi" title="Apagado general de emergencia en todas las aulas">
                                    <i class="icono ico-encendido"></i>
                                    <span>Apagar Todo</span>
                                </button>
                            </div>
                        </div>

                        <!-- Barra de filtros rapidos del tablero -->
                        <div class="filtros-barra caja-flex flex-envolver alinear-centro separacion-2 margen-arriba-2 margen-abajo-2">
                            <div class="grupo-entrada grupo-entrada-chico" style="max-width: 240px;">
                                <span class="texto-grupo-entrada"><i class="icono ico-buscar"></i></span>
                                <input type="text" id="filtroTableroTexto" class="campo-texto" placeholder="Buscar espacio...">
                            </div>
                            <select id="filtroTableroTipo" class="campo-selector selector-chico" style="width: auto; min-width: 165px;">
                                <option value="">Todos los tipos</option>
                            </select>
                            <div class="grupo-botones" role="group" aria-label="Filtro por estado">
                                <button type="button" class="boton boton-borde-secundario boton-chico activo" data-filtro-estado="todos">Todos</button>
                                <button type="button" class="boton boton-borde-secundario boton-chico" data-filtro-estado="encendidos">Con equipos encendidos</button>
                                <button type="button" class="boton boton-borde-secundario boton-chico" data-filtro-estado="en-linea">Solo conectados</button>
                            </div>
                        </div>

                        <div id="avisoTableroAulas" class="margen-abajo-2"></div>
                        <div id="grillaTableroAulas" style="display:grid; grid-template-columns:repeat(auto-fit, minmax(280px, 1fr)); gap:16px; margin-top:12px;">
                            <div class="texto-centro relleno-y-3 texto-secundario" style="grid-column:1/-1;">Cargando estado de las aulas...</div>
                        </div>
                    </div>

                    <!-- Gestion de tipos de espacio personalizados -->
                    <div class="tarjeta-seccion tarjeta sombra-chica margen-arriba-3">
                        <div class="seccion-encabezado margen-abajo-2">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Tipos de Espacio</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Creá nuevas categorías (ej. SUM, Biblioteca, Dirección, Preceptoría) para clasificar los salones.</p>
                            </div>
                        </div>
                        <div id="avisoTiposEspacio"></div>
                        <div id="listaTiposEspacio" class="caja-flex flex-envolver separacion-2 margen-abajo-3">
                            <span class="texto-secundario texto-chico">Cargando tipos...</span>
                        </div>
                        <form id="formularioTipoEspacio" class="caja-flex flex-envolver alinear-fin separacion-2 relleno-arriba-2 borde-arriba">
                            <div class="campo-grupo flex-crecer" style="min-width: 200px;">
                                <label for="nuevoTipoNombre" class="etiqueta-campo">Nuevo Tipo de Espacio</label>
                                <input type="text" class="campo-texto campo-chico" id="nuevoTipoNombre" placeholder="ej. Dirección, Sala de Profesores, SUM..." required maxlength="60">
                            </div>
                            <div class="campo-grupo" style="min-width: 170px;">
                                <label for="nuevoTipoIcono" class="etiqueta-campo">Ícono</label>
                                <select id="nuevoTipoIcono" class="campo-selector selector-chico">
                                    <option value="ico-puerta">Puerta / Aula</option>
                                    <option value="ico-procesador">Tecnología / Laboratorio</option>
                                    <option value="ico-herramientas">Herramientas / Taller</option>
                                    <option value="ico-personas">Personas / SUM</option>
                                    <option value="ico-libro">Libros / Biblioteca</option>
                                    <option value="ico-edificio">Edificio / Sector</option>
                                    <option value="ico-maletin">Oficina / Dirección</option>
                                    <option value="ico-computadora">Informática / Sala PC</option>
                                    <option value="ico-pizarra">Salón de Actos</option>
                                    <option value="ico-academico">Académico</option>
                                </select>
                            </div>
                            <button type="submit" class="boton boton-primario boton-chico relleno-x-3 peso-medio">
                                <i class="icono ico-mas-circulo"></i>
                                <span>Agregar Tipo</span>
                            </button>
                        </form>
                    </div>

                    <!-- Catalogo de espacios fisicos y alta/edicion -->
                    <div class="tarjeta-seccion tarjeta sombra-chica margen-arriba-3">
                        <div class="seccion-encabezado">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Catálogo de Espacios Físicos y Cuentas</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Configure aulas, laboratorios, talleres y sus cuentas de acceso.</p>
                            </div>
                        </div>
                        <div id="avisoFormularioAula"></div>
                        <div class="tabla-desplazable borde redondeado-3">
                            <table class="tabla tabla-resaltada alinear-medio margen-abajo-0 tabla-espacios">
                                <thead class="tabla-encabezado">
                                    <tr>
                                        <th>Nombre</th>
                                        <th>Tipo</th>
                                        <th>Cuenta de Acceso</th>
                                        <th>Estado</th>
                                        <th class="texto-derecha">Acciones</th>
                                    </tr>
                                </thead>
                                <tbody id="cuerpoTablaAulas">
                                    <tr><td colspan="5" class="texto-centro relleno-y-4 texto-secundario">Cargando listado de espacios...</td></tr>
                                </tbody>
                            </table>
                        </div>

                        <!-- Formulario de alta y edicion de espacios -->
                        <div class="margen-arriba-4 relleno-arriba-3 borde-arriba">
                            <h4 id="tituloFormularioAula" class="titulo-6 peso-negrita texto-secundario margen-abajo-3">Dar de alta nuevo espacio físico</h4>
                            <form id="formularioAula">
                                <input type="hidden" id="campoAulaId" value="0">
                                <div class="formulario-grilla">
                                    <div class="campo-grupo ocupar-2-col">
                                        <label for="aulaNombre" class="etiqueta-campo">Nombre del Espacio (y Usuario de Acceso)</label>
                                        <input type="text" class="campo-texto" id="aulaNombre" placeholder="ej. Aula 102, Laboratorio 2, Taller..." required>
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="aulaTipo" class="etiqueta-campo">Tipo de Espacio</label>
                                        <select id="aulaTipo" class="campo-selector" required>
                                            <option value="Aula">Aula</option>
                                            <option value="Laboratorio">Laboratorio</option>
                                            <option value="Taller">Taller</option>
                                        </select>
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="aulaClave" id="etiquetaAulaClave" class="etiqueta-campo">Contraseña de Acceso</label>
                                        <input type="password" class="campo-texto" id="aulaClave" placeholder="Dejar en blanco para mantener o usar aula123">
                                    </div>
                                </div>
                                <div class="caja-flex separacion-2 margen-arriba-2">
                                    <button type="submit" class="boton boton-primario">
                                        <i class="icono ico-tilde-circulo"></i>
                                        <span id="textoBotonGuardarAula">Guardar Espacio</span>
                                    </button>
                                    <button type="button" id="botonLimpiarFormularioAula" class="boton boton-borde-secundario">Cancelar / Limpiar</button>
                                </div>
                            </form>
                        </div>
                    </div>
                </div>

                <!-- PESTANA 2: HORARIOS DE CIERRE AUTOMATICO (AHORRO ENERGETICO) -->
                <div id="pestana-horarios" class="contenido-pestana">
                    <div class="tarjeta-seccion tarjeta sombra-chica">
                        <div class="seccion-encabezado caja-flex justificar-extremos alinear-centro flex-envolver separacion-2">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Horarios de Cierre Automático (Ahorro Energético)</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Programá el apagado automático al finalizar cada turno para evitar consumos innecesarios.</p>
                            </div>
                            <span class="insignia insignia-secundaria relleno-x-3 relleno-y-2" id="insigniaHoraServidor">
                                <i class="icono ico-reloj margen-der-1"></i>Hora equipo: --:--
                            </span>
                        </div>
                        <div id="avisoFormularioHorario"></div>
                        <div class="tabla-desplazable borde redondeado-3">
                            <table class="tabla tabla-resaltada alinear-medio margen-abajo-0 tabla-espacios">
                                <thead class="tabla-encabezado">
                                    <tr>
                                        <th>Regla</th>
                                        <th>Hora</th>
                                        <th>Días</th>
                                        <th>Acción</th>
                                        <th>Estado</th>
                                        <th class="texto-derecha">Acciones</th>
                                    </tr>
                                </thead>
                                <tbody id="cuerpoTablaHorarios">
                                    <tr><td colspan="6" class="texto-centro relleno-y-4 texto-secundario">Cargando horarios automáticos...</td></tr>
                                </tbody>
                            </table>
                        </div>

                        <div class="margen-arriba-4 relleno-arriba-3 borde-arriba">
                            <h4 class="titulo-6 peso-negrita texto-secundario margen-abajo-3">Programar nuevo horario de apagado</h4>
                            <form id="formularioHorario">
                                <div class="formulario-grilla">
                                    <div class="campo-grupo">
                                        <label for="horarioNombre" class="etiqueta-campo">Nombre de la Regla</label>
                                        <input type="text" class="campo-texto" id="horarioNombre" placeholder="ej. Cierre Turno Tarde" required maxlength="100">
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="horarioHora" class="etiqueta-campo">Hora de Ejecución</label>
                                        <input type="time" class="campo-texto" id="horarioHora" value="18:30" required>
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="horarioDias" class="etiqueta-campo">Días de la Semana</label>
                                        <select id="horarioDias" class="campo-selector">
                                            <option value="1,2,3,4,5" selected>Lunes a Viernes</option>
                                            <option value="1,2,3,4,5,6">Lunes a Sábado</option>
                                            <option value="1,2,3,4,5,6,7">Todos los días</option>
                                        </select>
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="horarioAccion" class="etiqueta-campo">Qué Apagar</label>
                                        <select id="horarioAccion" class="campo-selector">
                                            <option value="todo" selected>Todo (Luces, Aire y Proyector)</option>
                                            <option value="luces">Solo Luces</option>
                                            <option value="aire">Solo Aires Acondicionados</option>
                                            <option value="proyector">Solo Proyectores</option>
                                        </select>
                                    </div>
                                </div>
                                <div class="caja-flex separacion-2 margen-arriba-2">
                                    <button type="submit" class="boton boton-primario">
                                        <i class="icono ico-reloj-lleno"></i>
                                        <span>Guardar Horario</span>
                                    </button>
                                </div>
                            </form>
                        </div>
                    </div>
                </div>

                <!-- PESTANA 3: GESTION DE ADMINISTRADORES Y DIRECTIVOS -->
                <div id="pestana-usuarios" class="contenido-pestana">
                    <div class="tarjeta-seccion tarjeta sombra-chica">
                        <div class="seccion-encabezado">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Administradores y Directivos</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Creá cuentas con acceso administrativo completo para directivos, regentes o preceptores.</p>
                            </div>
                        </div>

                        <div class="tabla-desplazable borde redondeado-3">
                            <table class="tabla tabla-resaltada alinear-medio margen-abajo-0 tabla-espacios">
                                <thead class="tabla-encabezado">
                                    <tr>
                                        <th>Usuario</th>
                                        <th>Nombre Completo</th>
                                        <th>Estado</th>
                                        <th class="texto-derecha">Acciones</th>
                                    </tr>
                                </thead>
                                <tbody id="cuerpoTablaUsuarios">
                                    <tr><td colspan="4" class="texto-centro relleno-y-4 texto-secundario">Cargando administradores...</td></tr>
                                </tbody>
                            </table>
                        </div>

                        <!-- Formulario de alta y edicion de administradores -->
                        <div class="margen-arriba-4 relleno-arriba-3 borde-arriba">
                            <h4 id="tituloFormularioUsuario" class="titulo-6 peso-negrita texto-secundario margen-abajo-3">Dar de alta nuevo administrador</h4>
                            <div id="avisoFormularioUsuario"></div>
                            <form id="formularioUsuario">
                                <input type="hidden" id="usrId" value="0">
                                <input type="hidden" id="usrRol" value="admin">
                                <div class="formulario-grilla">
                                    <div class="campo-grupo">
                                        <label for="usrUsuario" class="etiqueta-campo">Usuario de acceso</label>
                                        <input type="text" class="campo-texto" id="usrUsuario" placeholder="ej. direccion, regente" required pattern="[a-zA-Z0-9_.\-]{3,50}">
                                    </div>
                                    <div class="campo-grupo ocupar-2-col">
                                        <label for="usrNombre" class="etiqueta-campo">Nombre Completo / Cargo</label>
                                        <input type="text" class="campo-texto" id="usrNombre" placeholder="ej. Dirección - Prof. Gómez" required>
                                    </div>
                                    <div class="campo-grupo">
                                        <label for="usrClave" id="etiquetaUsrClave" class="etiqueta-campo">Contraseña</label>
                                        <input type="password" class="campo-texto" id="usrClave" placeholder="Mínimo 4 caracteres">
                                    </div>
                                </div>
                                <div class="caja-flex separacion-2 margen-arriba-2">
                                    <button type="submit" class="boton boton-primario">
                                        <i class="icono ico-persona-tilde"></i>
                                        <span id="textoBotonGuardarUsuario">Crear Administrador</span>
                                    </button>
                                    <button type="button" id="botonLimpiarFormularioUsuario" class="boton boton-borde-secundario">Cancelar / Limpiar</button>
                                </div>
                            </form>
                        </div>
                    </div>
                </div>

                <!-- PESTANA 4: REGISTRO DE EVENTOS CON FILTROS Y EXPORTACION CSV -->
                <div id="pestana-registro" class="contenido-pestana">
                    <div class="tarjeta-seccion tarjeta sombra-chica">
                        <div class="seccion-encabezado caja-flex justificar-extremos alinear-centro flex-envolver separacion-2">
                            <div>
                                <h3 class="titulo-6 peso-negrita margen-abajo-1">Registro de Eventos del Sistema</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Historial completo de encendidos, apagados, inicios de sesión y cierres automáticos.</p>
                            </div>
                            <button type="button" id="botonExportarRegistroCsv" class="boton boton-borde-exito boton-chico relleno-x-3 peso-medio">
                                <i class="icono ico-planilla"></i>
                                <span>Exportar Excel (CSV)</span>
                            </button>
                        </div>

                        <!-- Barra de filtros del registro de eventos -->
                        <div class="filtros-barra caja-flex flex-envolver alinear-centro separacion-2 margen-abajo-3">
                            <select id="filtroRegistroAula" class="campo-selector selector-chico" style="width: auto; min-width: 170px;">
                                <option value="">Todos los espacios</option>
                            </select>
                            <select id="filtroRegistroEvento" class="campo-selector selector-chico" style="width: auto; min-width: 170px;">
                                <option value="">Todos los eventos</option>
                                <option value="LUCES">Luces</option>
                                <option value="AIRE">Aire Acondicionado</option>
                                <option value="PROYECTOR">Proyector</option>
                                <option value="ESCENA">Escenas Rápidas</option>
                                <option value="APAGADO_GLOBAL">Apagado Global / Horarios</option>
                                <option value="SESION">Inicios / Cierres de Sesión</option>
                            </select>
                            <div class="grupo-entrada grupo-entrada-chico" style="max-width: 240px;">
                                <span class="texto-grupo-entrada"><i class="icono ico-buscar"></i></span>
                                <input type="text" id="filtroRegistroTexto" class="campo-texto" placeholder="Buscar en detalle...">
                            </div>
                        </div>

                        <div class="tabla-desplazable borde redondeado-3">
                            <table class="tabla tabla-resaltada alinear-medio margen-abajo-0 tabla-espacios">
                                <thead class="tabla-encabezado">
                                    <tr>
                                        <th>Hora</th>
                                        <th>Espacio</th>
                                        <th>Origen</th>
                                        <th>Evento</th>
                                        <th>Detalle</th>
                                    </tr>
                                </thead>
                                <tbody id="cuerpoTablaRegistro">
                                    <tr><td colspan="5" class="texto-centro relleno-y-4 texto-secundario">Cargando eventos...</td></tr>
                                </tbody>
                            </table>
                        </div>
                    </div>
                </div>
            </section>
        </div>
    </div>

    <!-- =======================================================================
         5. VENTANA MODAL: CENTRO DE CONFIGURACION Y PERFIL (AMBOS ROLES)
         ======================================================================= -->
    <div id="ventanaConfigApariencia" class="ventana-fondo" role="dialog" aria-modal="true" aria-labelledby="tituloVentanaApariencia">
        <div class="ventana-panel tarjeta sombra">
            <div class="ventana-cabecera">
                <h3 id="tituloVentanaApariencia" class="titulo-6 peso-negrita margen-abajo-0">
                    <i class="icono ico-controles texto-primario"></i>
                    <span>Centro de Configuración</span>
                </h3>
                <button type="button" id="botonCerrarConfig" class="boton-cerrar ventana-cerrar" aria-label="Cerrar"></button>
            </div>

            <!-- Pestanas de navegacion interna de la ventana modal -->
            <div class="ventana-pestanas" role="tablist">
                <button type="button" class="ventana-boton-pestana activo" data-config-pestana="config-pestana-apariencia">
                    <i class="icono ico-paleta margen-der-1"></i>
                    <span>Apariencia y Accesibilidad</span>
                </button>
                <button type="button" class="ventana-boton-pestana" data-config-pestana="config-pestana-perfil">
                    <i class="icono ico-persona-config margen-der-1"></i>
                    <span>Mi Perfil y Seguridad</span>
                </button>
            </div>

            <div class="ventana-cuerpo">
                <!-- PESTANA 1: APARIENCIA Y ACCESIBILIDAD -->
                <div id="config-pestana-apariencia" class="panel-pestana-config activo">
                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Tema de Fondo</span>
                        </div>
                        <div class="grilla-opciones-preferencia columnas-3">
                            <button type="button" class="boton-preferencia" data-pref-tema="claro">
                                <i class="icono ico-sol"></i>
                                <span>Claro</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-tema="oscuro">
                                <i class="icono ico-luna"></i>
                                <span>Oscuro</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-tema="auto">
                                <i class="icono ico-contraste"></i>
                                <span>Automático</span>
                            </button>
                        </div>
                    </div>

                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Color Primario</span>
                        </div>
                        <div class="grilla-opciones-preferencia columnas-3">
                            <button type="button" class="boton-preferencia" data-pref-acento="azul">
                                <span class="color-circulo" style="background:#0d6efd;"></span>
                                <span>Azul</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-acento="esmeralda">
                                <span class="color-circulo" style="background:#198754;"></span>
                                <span>Verde</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-acento="cian">
                                <span class="color-circulo" style="background:#0dcaf0;"></span>
                                <span>Celeste</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-acento="violeta">
                                <span class="color-circulo" style="background:#6610f2;"></span>
                                <span>Índigo</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-acento="coral">
                                <span class="color-circulo" style="background:#dc3545;"></span>
                                <span>Rojo</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-acento="dorado">
                                <span class="color-circulo" style="background:#6c757d;"></span>
                                <span>Gris Neutro</span>
                            </button>
                        </div>
                        <div class="fila-color-personalizado">
                            <span>Selector de Color Personalizado:</span>
                            <div class="caja-flex alinear-centro separacion-2">
                                <input type="color" id="campoColorPersonalizado" class="campo-texto campo-color selector-color" value="#0d6efd" title="Elegir color personalizado">
                                <button type="button" id="botonAplicarColorPersonalizado" class="boton boton-borde-secundario boton-chico">Aplicar color</button>
                            </div>
                        </div>
                    </div>

                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Tipografía del Panel</span>
                        </div>
                        <div class="grilla-opciones-preferencia columnas-3">
                            <button type="button" class="boton-preferencia" data-pref-fuente="sans">
                                <span>Moderna</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-fuente="serif">
                                <span>Clásica</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-fuente="mono">
                                <span>Monoespaciada</span>
                            </button>
                        </div>
                    </div>

                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Unidad de Temperatura</span>
                        </div>
                        <div class="grilla-opciones-preferencia">
                            <button type="button" class="boton-preferencia" data-pref-unidad-temp="C">
                                <i class="icono ico-termometro"></i>
                                <span>Grados Celsius (°C)</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-unidad-temp="F">
                                <i class="icono ico-termometro-sol"></i>
                                <span>Grados Fahrenheit (°F)</span>
                            </button>
                        </div>
                    </div>

                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Escala de Texto y Botones</span>
                            <strong id="etiquetaEscalaPorcentaje" class="texto-primario">100%</strong>
                        </div>
                        <div class="envoltura-deslizador-escala">
                            <span>85%</span>
                            <input type="range" id="deslizadorEscalaTexto" class="barra-rango deslizador-rango" min="85" max="130" step="5" value="100">
                            <span>130%</span>
                        </div>
                    </div>

                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Densidad de las Tarjetas</span>
                        </div>
                        <div class="grilla-opciones-preferencia">
                            <button type="button" class="boton-preferencia" data-pref-densidad="comoda">
                                <span>Cómoda (Expandida)</span>
                            </button>
                            <button type="button" class="boton-preferencia" data-pref-densidad="compacta">
                                <span>Compacta</span>
                            </button>
                        </div>
                    </div>

                    <div class="grupo-preferencia margen-abajo-0">
                        <div class="titulo-grupo-preferencia">
                            <span>Accesibilidad Visual</span>
                        </div>
                        <label class="fila-interruptor" for="casillaAltoContraste">
                            <div>
                                <strong>Modo Alto Contraste</strong>
                                <small>Bordes y textos más definidos para ver mejor con el reflejo del proyector</small>
                            </div>
                            <input type="checkbox" id="casillaAltoContraste" class="casilla-marca casilla-interruptor">
                        </label>
                        <label class="fila-interruptor" for="casillaReducirAnim">
                            <div>
                                <strong>Reducir Animaciones</strong>
                                <small>Desactiva efectos de transición y pulsos visuales</small>
                            </div>
                            <input type="checkbox" id="casillaReducirAnim" class="casilla-marca casilla-interruptor">
                        </label>
                    </div>
                </div>

                <!-- PESTANA 2: MI PERFIL Y SEGURIDAD -->
                <div id="config-pestana-perfil" class="panel-pestana-config">
                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Datos de la Cuenta Actual</span>
                        </div>
                        <div class="fila-interruptor">
                            <div>
                                <strong>Usuario: <span id="perfilUsuarioTxt">--</span></strong>
                                <small>Rol asignado: <span id="perfilRolTxt">--</span></small>
                            </div>
                            <span id="perfilRolInsignia" class="etiqueta-rol insignia insignia-primaria">--</span>
                        </div>
                    </div>

                    <!-- Formulario 1: editar nombre visible -->
                    <div class="grupo-preferencia">
                        <div class="titulo-grupo-preferencia">
                            <span>Editar mi Nombre Visible</span>
                        </div>
                        <div id="avisoPerfilNombre"></div>
                        <form id="formularioPerfilNombre">
                            <div class="campo-grupo">
                                <label for="campoPerfilNombre" class="etiqueta-campo">Nombre Completo (visible en el sistema)</label>
                                <input type="text" class="campo-texto" id="campoPerfilNombre" value="" required maxlength="100">
                            </div>
                            <button type="submit" class="boton boton-primario boton-chico margen-arriba-2">
                                <i class="icono ico-tilde"></i>
                                <span>Guardar Nombre</span>
                            </button>
                        </form>
                    </div>

                    <!-- Formulario 2: cambiar contrasena -->
                    <div class="grupo-preferencia margen-abajo-0 borde-arriba relleno-arriba-3">
                        <div class="titulo-grupo-preferencia">
                            <span>Cambiar mi Contraseña</span>
                        </div>
                        <div id="avisoPerfilClave"></div>
                        <form id="formularioPerfilClave">
                            <div class="campo-grupo">
                                <label for="campoClaveActual" class="etiqueta-campo">Contraseña Actual</label>
                                <input type="password" class="campo-texto" id="campoClaveActual" required autocomplete="current-password" placeholder="Ingrese su contraseña actual">
                            </div>
                            <div class="grilla-opciones-preferencia margen-arriba-2">
                                <div class="campo-grupo">
                                    <label for="campoClaveNueva" class="etiqueta-campo">Nueva Contraseña</label>
                                    <input type="password" class="campo-texto" id="campoClaveNueva" required minlength="4" autocomplete="new-password" placeholder="Mínimo 4 caracteres">
                                </div>
                                <div class="campo-grupo">
                                    <label for="campoClaveConfirmar" class="etiqueta-campo">Confirmar Nueva Contraseña</label>
                                    <input type="password" class="campo-texto" id="campoClaveConfirmar" required minlength="4" autocomplete="new-password" placeholder="Repita la contraseña">
                                </div>
                            </div>
                            <button type="submit" class="boton boton-primario boton-chico margen-arriba-2">
                                <i class="icono ico-llave"></i>
                                <span>Actualizar Contraseña</span>
                            </button>
                        </form>
                    </div>
                </div>
            </div>

            <div class="ventana-pie">
                <button type="button" id="botonRestablecerApariencia" class="boton boton-borde-secundario boton-chico">
                    <span>Restablecer valores por defecto</span>
                </button>
                <button type="button" id="botonCerrarConfigPie" class="boton boton-primario boton-chico">
                    <span>Listo</span>
                </button>
            </div>
        </div>
    </div>

    <!-- Logica principal del panel (se inyecta comprimida desde el ESP32) -->
    <script src="assets/js/panel.js"></script>
</body>
</html>
