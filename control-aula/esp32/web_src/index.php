<!DOCTYPE html>
<!-- =========================================================================
     INTERFAZ PRINCIPAL - CONTROL DE AULA v4.1
     Diseño claro y directo pensado para cualquier docente o directivo sin
     conocimientos técnicos: navegación en barra lateral (PC) y barra inferior
     (celular), textos cotidianos y confirmación en acciones críticas.
     ========================================================================= -->
<html lang="es" data-tema="claro" data-acento="azul" data-fuente="sans" data-densidad="comoda" data-contraste="normal" data-movimiento="normal">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, viewport-fit=cover">
    <meta name="theme-color" content="#1e293b">
    <meta name="mobile-web-app-capable" content="yes">
    <meta name="apple-mobile-web-app-capable" content="yes">
    <meta name="apple-mobile-web-app-status-bar-style" content="default">
    <meta name="apple-mobile-web-app-title" content="Control Aula">

    <link rel="manifest" href="manifest.json">
    <link rel="icon" type="image/svg+xml" href="assets/icons/icon.svg">
    <link rel="apple-touch-icon" href="assets/icons/icon-192.png">

    <meta name="token-csrf" content="">
    <meta name="rol-usuario" content="aula">
    <meta name="id-usuario" content="0">
    <meta name="id-aula-usuario" content="1">

    <title>Control de Aula</title>

    <script>
        window.PREFS_SERVIDOR_DB = null;
        window.AULA_SESION_ID = 1;
        window.ROL_USUARIO = "aula";
        (function () {
            try {
                var prefs = JSON.parse(localStorage.getItem('control_aula_prefs_v3') || '{}');
                var raiz = document.documentElement;
                var tema = prefs.tema || 'claro';
                if (tema === 'auto') {
                    tema = (window.matchMedia && window.matchMedia('(prefers-color-scheme: light)').matches) ? 'claro' : 'oscuro';
                }
                raiz.setAttribute('data-tema', tema);
                raiz.setAttribute('data-acento', prefs.acento || 'azul');
                if (prefs.fuente) raiz.setAttribute('data-fuente', prefs.fuente);
                if (prefs.densidad) raiz.setAttribute('data-densidad', prefs.densidad);
                if (prefs.altoContraste) raiz.setAttribute('data-contraste', 'alto');
                if (prefs.reducirAnimaciones) raiz.setAttribute('data-movimiento', 'reducido');
                if (prefs.escalaPct) {
                    var pct = Math.max(85, Math.min(130, parseInt(prefs.escalaPct, 10) || 100));
                    raiz.style.setProperty('--escala-interfaz', (pct / 100).toFixed(2));
                }
                if (prefs.acento === 'personalizado' && prefs.colorPersonalizado) {
                    raiz.style.setProperty('--color-primario', prefs.colorPersonalizado);
                    raiz.style.setProperty('--color-primario-hover', prefs.colorPersonalizado);
                    raiz.style.setProperty('--texto-destacado', prefs.colorPersonalizado);
                }
            } catch (e) {}
        })();
    </script>

    <link rel="stylesheet" href="assets/css/estilos.css">
</head>
<body>
    <div class="armazon-app">

        <!-- ===============================================================
             1. BARRA LATERAL DE ESCRITORIO (>= 860px)
             =============================================================== -->
        <aside class="barra-lateral" aria-label="Navegación principal">
            <div class="lateral-marca">
                <div class="lateral-logo">
                    <i class="icono ico-controles"></i>
                </div>
                <div class="lateral-marca-txt">
                    <strong>Control de Aula</strong>
                    <span>Panel Escolar</span>
                </div>
            </div>

            <nav class="lateral-menu">
                <span class="lateral-grupo-titulo solo-admin" style="display:none;">Administración</span>
                <button type="button" class="item-nav solo-admin" data-ir-vista="vista-espacios" style="display:none;">
                    <i class="icono ico-edificio"></i>
                    <span>Espacios</span>
                </button>
                <button type="button" class="item-nav solo-admin" data-ir-vista="vista-infrarrojo" style="display:none;">
                    <i class="icono ico-remoto"></i>
                    <span>Controles Remotos</span>
                </button>
                <button type="button" class="item-nav solo-admin" data-ir-vista="vista-horarios" style="display:none;">
                    <i class="icono ico-reloj"></i>
                    <span>Horarios</span>
                </button>
                <button type="button" class="item-nav solo-admin" data-ir-vista="vista-sistema" style="display:none;">
                    <i class="icono ico-registro"></i>
                    <span>Historial y Cuentas</span>
                </button>

                <span class="lateral-grupo-titulo">Salón</span>
                <button type="button" class="item-nav activo" data-ir-vista="vista-aula">
                    <i class="icono ico-casa"></i>
                    <span>Control del Aula</span>
                </button>
                <button type="button" class="item-nav" data-ir-vista="vista-gestos">
                    <i class="icono ico-telefono"></i>
                    <span>Control por Gestos</span>
                    <span id="puntoGestosLateral" class="punto-activo-nav" style="display:none;"></span>
                </button>
            </nav>

            <div class="lateral-pie">
                <button type="button" class="item-nav" data-ir-vista="vista-ajustes">
                    <i class="icono ico-engranaje"></i>
                    <span class="texto-usuario-sesion">Preferencias</span>
                </button>
                <a href="logout.php" class="item-nav item-nav-salir accion-cerrar-sesion">
                    <i class="icono ico-salir"></i>
                    <span>Cerrar sesión</span>
                </a>
            </div>
        </aside>

        <!-- ===============================================================
             2. COLUMNA PRINCIPAL (BARRA SUPERIOR COMPACTA + VISTAS)
             =============================================================== -->
        <div class="columna-principal">

            <header class="barra-superior">
                <div class="superior-izquierda">
                    <div class="selector-espacio-sup solo-admin" style="display:none;">
                        <i class="icono ico-puerta texto-primario"></i>
                        <select id="selectorAulaCabecera" class="selector-aula-limpio" aria-label="Espacio activo">
                            <option value="1">Aula 101</option>
                        </select>
                    </div>

                    <div class="etiqueta-espacio-sup solo-aula" style="display:none;">
                        <i class="icono ico-puerta texto-primario"></i>
                        <strong class="texto-aula-fija">Aula 101</strong>
                    </div>

                    <div id="insigniaConexion" class="pildora-enlace sin-conexion" title="Estado de conexión con el aula">
                        <span class="punto-enlace"></span>
                        <span id="textoConexion">Conectando</span>
                    </div>
                </div>

                <div class="superior-derecha">
                    <button type="button" id="botonTemaRapido" class="boton-icono-sup" title="Cambiar modo claro u oscuro" aria-label="Cambiar tema">
                        <i id="iconoTemaRapido" class="icono ico-luna"></i>
                    </button>
                    <button type="button" class="boton-icono-sup solo-movil" data-ir-vista="vista-ajustes" title="Preferencias y perfil" aria-label="Preferencias">
                        <i class="icono ico-engranaje"></i>
                    </button>
                    <a href="logout.php" class="boton-icono-sup boton-salir-sup solo-movil accion-cerrar-sesion" title="Cerrar sesión" aria-label="Salir">
                        <i class="icono ico-salir"></i>
                    </a>
                </div>
            </header>

            <!-- ===========================================================
                 CONTENEDOR DE VISTAS (UNA SOLA ACTIVA A LA VEZ)
                 =========================================================== -->
            <main class="area-trabajo">

                <!-- =======================================================
                     VISTA 1: CONTROL REMOTO DEL AULA (DOCENTES Y ADMIN)
                     ======================================================= -->
                <section id="vista-aula" class="vista-app activa" aria-label="Control remoto del aula">

                    <!-- Barra superior compacta solo para Admin (volver a Espacios) -->
                    <div class="remoto-barra-volver solo-admin" style="display:none;">
                        <button type="button" id="botonVolverEspacios" class="boton boton-sutil boton-chico">
                            <i class="icono ico-edificio"></i>
                            <span>Volver a todos los espacios</span>
                        </button>
                    </div>

                    <!-- Carcasa fisica realista de Control Remoto Universal -->
                    <div class="remoto-carcasa">

                        <!-- Ventana infrarroja superior + LED emisor -->
                        <div class="remoto-emisor-top" aria-hidden="true">
                            <span class="remoto-ventana-ir"></span>
                            <span id="ledEmisorRemoto" class="remoto-led-ir"></span>
                        </div>

                        <!-- Pantalla LCD digital retroiluminada -->
                        <div class="remoto-pantalla">
                            <div class="remoto-pantalla-cabecera">
                                <span class="remoto-pantalla-etiqueta">SALÓN</span>
                                <h2 id="tituloSalonActivo" class="remoto-pantalla-salon">Aula 101</h2>
                            </div>
                            <div class="remoto-pantalla-estados">
                                <button type="button" id="dispEstadoLuz" class="remoto-disp-item" data-modo-remoto="luces">
                                    <span>LUZ</span>
                                    <strong id="estadoTextoLuces">Apagada</strong>
                                </button>
                                <button type="button" id="dispEstadoAire" class="remoto-disp-item" data-modo-remoto="aire">
                                    <span>AIRE</span>
                                    <strong id="subtituloEstadoAire">Apagado</strong>
                                </button>
                                <button type="button" id="dispEstadoProy" class="remoto-disp-item" data-modo-remoto="proyector">
                                    <span>PROY</span>
                                    <strong id="subtituloEstadoProy">Apagado</strong>
                                </button>
                            </div>
                        </div>

                        <!-- Teclas fisicas selectoras de equipo con LED indicador -->
                        <div class="remoto-selector-modo" role="tablist" aria-label="Elegir equipo a controlar">
                            <button type="button" class="remoto-modo-btn activo" data-modo-remoto="luces" role="tab" aria-selected="true">
                                <span class="remoto-modo-led"></span>
                                <i class="icono ico-lampara"></i>
                                <span>LUZ</span>
                            </button>
                            <button type="button" class="remoto-modo-btn" data-modo-remoto="aire" role="tab" aria-selected="false">
                                <span class="remoto-modo-led"></span>
                                <i class="icono ico-viento"></i>
                                <span>AIRE</span>
                            </button>
                            <button type="button" class="remoto-modo-btn" data-modo-remoto="proyector" role="tab" aria-selected="false">
                                <span class="remoto-modo-led"></span>
                                <i class="icono ico-proyector"></i>
                                <span>PROY</span>
                            </button>
                        </div>

                        <!-- PANEL 1: LUCES -->
                        <section id="tarjetaLuces" class="remoto-panel-equipo remoto-zona-luces activo" data-panel-remoto="luces">
                            <div class="remoto-etiqueta-equipo">
                                <span id="iconoLuces" class="remoto-zona-ico"><i class="icono ico-lampara"></i></span>
                                <span>ILUMINACIÓN DEL SALÓN</span>
                            </div>

                            <div class="remoto-par-redondos">
                                <button type="button" id="botonLucesEncender" class="remoto-tecla-redonda tecla-redonda-on">
                                    <i class="icono ico-encendido"></i>
                                    <span>ENCENDER</span>
                                </button>
                                <button type="button" id="botonLucesApagar" class="remoto-tecla-redonda tecla-redonda-off" disabled>
                                    <i class="icono ico-detener"></i>
                                    <span>APAGAR</span>
                                </button>
                            </div>

                            <button type="button" class="remoto-chip-gestos" data-ir-vista="vista-gestos">
                                <i class="icono ico-telefono"></i>
                                <span id="resumenGestosAula">Control por movimiento: apagado</span>
                            </button>
                        </section>

                        <!-- PANEL 2: AIRE ACONDICIONADO (SOLO ENCENDER Y APAGAR) -->
                        <section id="tarjetaAire" class="remoto-panel-equipo remoto-zona-aire" data-panel-remoto="aire">
                            <div class="remoto-etiqueta-equipo">
                                <span id="iconoAire" class="remoto-zona-ico"><i class="icono ico-viento"></i></span>
                                <span>AIRE ACONDICIONADO</span>
                                <span id="textoEquipoAire" class="remoto-marca-badge">BGH / Star</span>
                            </div>

                            <div class="remoto-par-redondos">
                                <button type="button" id="botonAireEncender" class="remoto-tecla-redonda tecla-redonda-on">
                                    <i class="icono ico-encendido"></i>
                                    <span>ENCENDER</span>
                                </button>
                                <button type="button" id="botonAireApagar" class="remoto-tecla-redonda tecla-redonda-off" disabled>
                                    <i class="icono ico-detener"></i>
                                    <span>APAGAR</span>
                                </button>
                            </div>
                        </section>

                        <!-- PANEL 3: PROYECTOR -->
                        <section id="tarjetaProyector" class="remoto-panel-equipo remoto-zona-proy" data-panel-remoto="proyector">
                            <div class="remoto-etiqueta-equipo">
                                <span id="iconoProyector" class="remoto-zona-ico"><i class="icono ico-proyector"></i></span>
                                <span>PROYECTOR</span>
                                <span id="textoEquipoProy" class="remoto-marca-badge">Epson</span>
                            </div>

                            <div class="remoto-par-teclas margen-abajo-3">
                                <button type="button" id="botonProyEncender" class="remoto-tecla remoto-tecla-on">
                                    <i class="icono ico-encendido"></i>
                                    <span>ENCENDER</span>
                                </button>
                                <button type="button" id="botonProyApagar" class="remoto-tecla remoto-tecla-off" disabled>
                                    <i class="icono ico-detener"></i>
                                    <span>APAGAR</span>
                                </button>
                            </div>

                            <div id="avisoPulsoProyector" class="aviso-pulso-ir" style="display:none;">
                                Confirmando apagado del proyector...
                            </div>

                            <div id="cuerpoControlesProy" class="remoto-teclado-proy inactivo">
                                <div class="remoto-subgrupo">
                                    <span class="remoto-etiqueta-grupo">FUENTE</span>
                                    <div class="remoto-fila-3" role="group" aria-label="Entrada de video">
                                        <button type="button" class="remoto-tecla remoto-tecla-goma activo" data-proy-fuente="hdmi1">HDMI 1</button>
                                        <button type="button" class="remoto-tecla remoto-tecla-goma" data-proy-fuente="hdmi2">HDMI 2</button>
                                        <button type="button" class="remoto-tecla remoto-tecla-goma" data-proy-fuente="vga">VGA</button>
                                    </div>
                                </div>

                                <div class="remoto-subgrupo">
                                    <span class="remoto-etiqueta-grupo">IMAGEN</span>
                                    <div class="remoto-par-teclas">
                                        <button type="button" id="botonProyCongelar" class="remoto-tecla remoto-tecla-goma">
                                            <i class="icono ico-pausa"></i>
                                            <span>CONGELAR</span>
                                        </button>
                                        <button type="button" id="botonProySilenciarPantalla" class="remoto-tecla remoto-tecla-goma">
                                            <i class="icono ico-ojo-tachado"></i>
                                            <span>NEGRO</span>
                                        </button>
                                    </div>
                                </div>

                                <div class="remoto-subgrupo">
                                    <span class="remoto-etiqueta-grupo">VOLUMEN</span>
                                    <div class="remoto-balancin-fisico">
                                        <button type="button" id="botonProyVolMenos" class="remoto-vol-extremo" aria-label="Bajar volumen">
                                            <i class="icono ico-menos"></i>
                                        </button>
                                        <button type="button" id="botonProyVolSilencio" class="remoto-vol-centro" aria-label="Silenciar volumen">
                                            <i class="icono ico-volumen-silencio"></i>
                                            <span>MUTE</span>
                                        </button>
                                        <button type="button" id="botonProyVolMas" class="remoto-vol-extremo" aria-label="Subir volumen">
                                            <i class="icono ico-mas"></i>
                                        </button>
                                    </div>
                                </div>
                            </div>
                        </section>

                        <!-- Grabado inferior estilo carcasa fisica -->
                        <div class="remoto-pie-grabado" aria-hidden="true">CONTROL AULA</div>

                    </div>
                </section>

                <!-- =======================================================
                     VISTA 2: CONTROL POR GESTOS (ACELEROMETRO)
                     ======================================================= -->
                <section id="vista-gestos" class="vista-app" aria-label="Control por movimiento">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Control por Movimiento</h2>
                            <p class="vista-descripcion">Prendé o apagá el aula moviendo el teléfono, sin tocar la pantalla.</p>
                        </div>
                    </div>

                    <div class="gestos-disposicion">
                        <div class="ficha-equipo gestos-principal">
                            <div class="gestos-visualizador">
                                <div class="zona-umbral zona-izq">Gesto</div>
                                <div id="graficoTelefonoInclinacion" class="silueta-telefono">
                                    <i class="icono ico-telefono"></i>
                                    <span id="pastillaAcelerometro" class="insignia-gesto">Apagado</span>
                                </div>
                                <div class="zona-umbral zona-der">Gesto</div>
                            </div>

                            <div class="barra-medidor-acel" aria-label="Nivel de movimiento">
                                <div id="barraNivelAcel" class="barra-medidor-relleno" style="width:0%;"></div>
                            </div>

                            <p id="avisoAcelerometro" class="gestos-estado-txt">
                                Tocá el botón de abajo para empezar a usar el sensor del teléfono.
                            </p>

                            <button type="button" id="botonToggleAcelerometro" class="boton boton-primario boton-grande ancho-100">
                                <i class="icono ico-encendido"></i>
                                <span id="textoBotonAcelerometro">Activar control por movimiento</span>
                            </button>

                            <div class="telemetria-sensor">
                                <div class="celda-eje"><span>Eje X</span><strong id="acelEjeX">0.0</strong></div>
                                <div class="celda-eje"><span>Eje Y</span><strong id="acelEjeY">0.0</strong></div>
                                <div class="celda-eje"><span>Eje Z</span><strong id="acelEjeZ">0.0</strong></div>
                                <div class="celda-eje"><span>Fuerza</span><strong id="acelFuerza">0.0 m/s²</strong></div>
                            </div>
                        </div>

                        <div class="ficha-equipo gestos-ajustes">
                            <div class="bloque-segmentos">
                                <label class="etiqueta-campo" for="selectorGestoAcel">Cómo mover el teléfono</label>
                                <select id="selectorGestoAcel" class="campo-selector">
                                    <option value="inclinacion" selected>Inclinar de costado (ideal Motorola)</option>
                                    <option value="sacudida">Agitar el teléfono</option>
                                </select>
                            </div>

                            <div class="bloque-segmentos">
                                <label class="etiqueta-campo" for="selectorAccionAcel">Qué hacer en el aula</label>
                                <select id="selectorAccionAcel" class="campo-selector">
                                    <option value="alternar_luces" selected>Prender / Apagar las luces</option>
                                    <option value="modo_proyeccion">Activar Modo Proyección</option>
                                    <option value="cerrar_aula">Apagar todo el aula</option>
                                </select>
                            </div>

                            <div class="bloque-segmentos">
                                <label class="etiqueta-campo" for="selectorSensibilidadAcel">Sensibilidad</label>
                                <select id="selectorSensibilidadAcel" class="campo-selector">
                                    <option value="suave">Suave</option>
                                    <option value="normal" selected>Normal</option>
                                    <option value="fuerte">Firme</option>
                                </select>
                            </div>
                        </div>
                    </div>
                </section>

                <!-- =======================================================
                     VISTA 3: ESPACIOS (SOLO ADMIN - DISEÑO LIMPIO Y LIVIANO)
                     ======================================================= -->
                <section id="vista-espacios" class="vista-app solo-admin" style="display:none;" aria-label="Gestión de espacios">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Espacios de la Escuela</h2>
                            <p id="resumenTextoEscuela" class="vista-descripcion">Cargando resumen de salones...</p>
                        </div>
                        <div class="acciones-encabezado">
                            <button type="button" id="botonNuevoEspacio" class="boton boton-primario">
                                <i class="icono ico-mas"></i>
                                <span>Agregar espacio</span>
                            </button>
                            <button type="button" id="botonApagarTodasAulas" class="boton boton-peligro">
                                <i class="icono ico-encendido"></i>
                                <span>Apagar todo</span>
                            </button>
                        </div>
                    </div>

                    <!-- Barra simple de busqueda + filtro + categorias -->
                    <div class="barra-herramientas-admin">
                        <div class="filtros-espacios">
                            <div class="entrada-con-icono entrada-compacta">
                                <i class="icono ico-buscar"></i>
                                <input type="text" id="filtroTableroTexto" class="campo-texto campo-chico" placeholder="Buscar salón...">
                            </div>
                            <select id="filtroTableroEstado" class="campo-selector selector-chico" style="width:auto;">
                                <option value="todos">Todos los salones</option>
                                <option value="encendidos">Solo con equipos encendidos</option>
                            </select>
                        </div>

                        <div class="acciones-corte-global">
                            <button type="button" id="botonAbrirModalTipos" class="boton boton-sutil boton-chico">
                                <i class="icono ico-edificio"></i>
                                <span>Categorías</span>
                            </button>
                            <button type="button" id="botonAbrirApagadoSelectivo" class="boton boton-sutil boton-chico">
                                <span>Apagar por servicio</span>
                            </button>
                        </div>
                    </div>

                    <!-- Grilla liviana de salones -->
                    <div id="grillaTableroAulas" class="grilla-tarjetas-espacios">
                        <div class="estado-vacio">Cargando espacios...</div>
                    </div>
                </section>

                <!-- =======================================================
                     VISTA 4: CONTROLES REMOTOS Y MARCAS (SOLO ADMIN)
                     ======================================================= -->
                <section id="vista-infrarrojo" class="vista-app solo-admin" style="display:none;" aria-label="Controles remotos de equipos">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Controles Remotos de Equipos</h2>
                            <p class="vista-descripcion">Si se cambia un aire acondicionado o proyector, agregá la marca nueva o copiá los botones desde su control remoto.</p>
                        </div>
                        <div class="acciones-encabezado">
                            <button type="button" id="botonNuevoPerfilIr" class="boton boton-primario">
                                <i class="icono ico-mas"></i>
                                <span>Agregar nueva marca</span>
                            </button>
                        </div>
                    </div>

                    <!-- Asignacion directa de marca al espacio seleccionado -->
                    <div class="ficha-equipo franja-asignacion-ir">
                        <div class="asignacion-ir-info">
                            <strong>Equipos instalados en <span id="nombreAulaAsignacionIr" class="texto-primario">Aula 101</span></strong>
                            <span>Elegí qué marca de aire y de proyector tiene este salón.</span>
                        </div>
                        <div class="asignacion-ir-controles">
                            <div class="campo-inline">
                                <label for="selectorAsignarAireIr">Marca de aire</label>
                                <select id="selectorAsignarAireIr" class="campo-selector selector-chico"></select>
                            </div>
                            <div class="campo-inline">
                                <label for="selectorAsignarProyIr">Marca de proyector</label>
                                <select id="selectorAsignarProyIr" class="campo-selector selector-chico"></select>
                            </div>
                            <button type="button" id="botonGuardarAsignacionIr" class="boton boton-primario boton-chico">
                                <i class="icono ico-tilde"></i>
                                <span>Guardar</span>
                            </button>
                        </div>
                    </div>

                    <!-- Catalogo de marcas guardadas -->
                    <div class="columnas-2-ir">
                        <div class="ficha-equipo">
                            <div class="subencabezado-ficha">
                                <h3><i class="icono ico-viento texto-primario"></i> Marcas de Aire Acondicionado</h3>
                            </div>
                            <div id="listaPerfilesAire" class="lista-perfiles-ir"></div>
                        </div>

                        <div class="ficha-equipo">
                            <div class="subencabezado-ficha">
                                <h3><i class="icono ico-proyector texto-primario"></i> Marcas de Proyector</h3>
                            </div>
                            <div id="listaPerfilesProy" class="lista-perfiles-ir"></div>
                        </div>
                    </div>

                    <!-- Lector de controles remotos -->
                    <div class="ficha-equipo margen-arriba-3">
                        <div class="subencabezado-ficha caja-flex justificar-extremos alinear-centro flex-envolver separacion-2">
                            <div>
                                <h3><i class="icono ico-remoto texto-primario"></i> Lector de Control Remoto</h3>
                                <p class="texto-secundario texto-chico margen-abajo-0">Apuntá cualquier control remoto hacia la caja del aula y apretá un botón para copiar su señal.</p>
                            </div>
                            <div class="caja-flex separacion-2">
                                <button type="button" id="botonRefrescarCapturasIr" class="boton boton-sutil boton-chico">Actualizar</button>
                                <button type="button" id="botonLimpiarCapturasIr" class="boton boton-sutil boton-chico">Limpiar</button>
                            </div>
                        </div>
                        <div id="listaCapturasRecientesIr" class="lista-capturas-ir">
                            <div class="estado-vacio-chico">Todavía no se recibió ninguna señal de control remoto.</div>
                        </div>
                    </div>
                </section>

                <!-- =======================================================
                     VISTA 5: HORARIOS AUTOMATICOS (SOLO ADMIN)
                     ======================================================= -->
                <section id="vista-horarios" class="vista-app solo-admin" style="display:none;" aria-label="Horarios automáticos">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Horarios de Apagado Automático</h2>
                            <p class="vista-descripcion">Programá a qué hora se apagan los equipos al terminar cada turno.</p>
                        </div>
                        <div class="acciones-encabezado">
                            <span id="insigniaHoraServidor" class="chip-reloj">
                                <i class="icono ico-reloj"></i><span>Hora: --:--</span>
                            </span>
                            <button type="button" id="botonNuevoHorario" class="boton boton-primario">
                                <i class="icono ico-mas"></i>
                                <span>Nuevo horario</span>
                            </button>
                        </div>
                    </div>

                    <div id="listaTarjetasHorarios" class="lista-reglas-horarios">
                        <div class="estado-vacio">Cargando horarios...</div>
                    </div>
                </section>

                <!-- =======================================================
                     VISTA 6: HISTORIAL, CUENTAS Y WI-FI (SOLO ADMIN)
                     ======================================================= -->
                <section id="vista-sistema" class="vista-app solo-admin" style="display:none;" aria-label="Historial, cuentas y Wi-Fi">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Historial y Cuentas</h2>
                            <p class="vista-descripcion">Consultá quién usó cada aula, administrá permisos y revisá el Wi-Fi del salón.</p>
                        </div>
                    </div>

                    <div class="control-segmentado barra-subvistas margen-abajo-3" role="tablist">
                        <button type="button" class="segmento-btn activo" data-subvista-sis="sis-registro">Historial</button>
                        <button type="button" class="segmento-btn" data-subvista-sis="sis-admins">Administradores</button>
                        <button type="button" class="segmento-btn" data-subvista-sis="sis-red">Wi-Fi del Aula</button>
                    </div>

                    <!-- Subvista A: Historial -->
                    <div id="sis-registro" class="subvista-sistema activa ficha-equipo">
                        <div class="barra-herramientas-admin margen-abajo-3">
                            <div class="filtros-espacios">
                                <select id="filtroRegistroAula" class="campo-selector selector-chico" style="width:auto;">
                                    <option value="">Todos los espacios</option>
                                </select>
                                <select id="filtroRegistroEvento" class="campo-selector selector-chico" style="width:auto;">
                                    <option value="">Todas las acciones</option>
                                    <option value="LUCES">Luces</option>
                                    <option value="AIRE">Aire acondicionado</option>
                                    <option value="PROYECTOR">Proyector</option>
                                    <option value="ESCENA">Escenas rápidas</option>
                                    <option value="SESION">Ingresos</option>
                                </select>
                                <div class="entrada-con-icono entrada-compacta">
                                    <i class="icono ico-buscar"></i>
                                    <input type="text" id="filtroRegistroTexto" class="campo-texto campo-chico" placeholder="Buscar...">
                                </div>
                            </div>
                            <button type="button" id="botonExportarRegistroCsv" class="boton boton-sutil boton-chico">
                                <i class="icono ico-planilla"></i>
                                <span>Descargar Excel</span>
                            </button>
                        </div>

                        <div class="tabla-desplazable">
                            <table class="tabla tabla-limpia">
                                <thead>
                                    <tr>
                                        <th>Hora</th>
                                        <th>Espacio</th>
                                        <th>Acción</th>
                                        <th>Detalle</th>
                                    </tr>
                                </thead>
                                <tbody id="cuerpoTablaRegistro">
                                    <tr><td colspan="4" class="estado-vacio-chico">Cargando historial...</td></tr>
                                </tbody>
                            </table>
                        </div>
                    </div>

                    <!-- Subvista B: Administradores -->
                    <div id="sis-admins" class="subvista-sistema ficha-equipo" style="display:none;">
                        <div class="subencabezado-ficha caja-flex justificar-extremos alinear-centro">
                            <h3>Cuentas con permiso directivo</h3>
                            <button type="button" id="botonNuevoAdmin" class="boton boton-primario boton-chico">
                                <i class="icono ico-mas"></i>
                                <span>Agregar administrador</span>
                            </button>
                        </div>
                        <div id="listaTarjetasUsuarios" class="lista-usuarios-admin"></div>
                    </div>

                    <!-- Subvista C: Wi-Fi del Aula (sin jerga tecnica) -->
                    <div id="sis-red" class="subvista-sistema ficha-equipo" style="display:none;">
                        <div class="subencabezado-ficha">
                            <h3>Conexión Wi-Fi del Aula</h3>
                            <p class="texto-secundario texto-chico margen-abajo-0">El equipo crea su propia red Wi-Fi para funcionar sin depender de Internet.</p>
                        </div>

                        <div class="grilla-diagnostico-red">
                            <div class="dato-red"><span>Nombre del Wi-Fi</span><strong id="redApSsid">ControlAula</strong></div>
                            <div class="dato-red"><span>Dirección de acceso</span><strong id="redApIp">192.168.4.1</strong></div>
                            <div class="dato-red"><span>Celulares conectados</span><strong id="redApClientes">0</strong></div>
                        </div>

                        <div class="borde-arriba relleno-arriba-3 margen-arriba-3">
                            <h4 class="titulo-6">Conectar al Wi-Fi de la escuela (opcional)</h4>
                            <p class="texto-secundario texto-chico">Solo hace falta si querés que el reloj del aula se ponga en hora automáticamente por Internet.</p>
                            <form id="formularioWifiOpcional" class="fila-wifi-opcional">
                                <input type="text" id="wifiSsidOpcional" class="campo-texto campo-chico" placeholder="Nombre del Wi-Fi escolar">
                                <input type="password" id="wifiClaveOpcional" class="campo-texto campo-chico" placeholder="Contraseña">
                                <button type="submit" class="boton boton-primario boton-chico">Conectar</button>
                                <button type="button" id="botonModoSoloAp" class="boton boton-sutil boton-chico">Restablecer Wi-Fi del aula</button>
                            </form>
                        </div>
                    </div>
                </section>

                <!-- =======================================================
                     VISTA 7: PREFERENCIAS Y CUENTA (AMBOS ROLES)
                     ======================================================= -->
                <section id="vista-ajustes" class="vista-app" aria-label="Preferencias y cuenta">
                    <div class="encabezado-vista">
                        <div>
                            <h2 class="vista-titulo">Preferencias y Cuenta</h2>
                            <p class="vista-descripcion">Ajustá el tamaño de letra, los colores y tu contraseña.</p>
                        </div>
                    </div>

                    <div class="columnas-2-ajustes">
                        <div class="ficha-equipo">
                            <h3 class="subtitulo-ficha">Pantalla y lectura</h3>

                            <div class="bloque-segmentos">
                                <span class="etiqueta-campo">Modo de pantalla</span>
                                <div class="control-segmentado columnas-3">
                                    <button type="button" class="segmento-btn boton-preferencia" data-pref-tema="claro">
                                        <i class="icono ico-sol"></i><span>Claro</span>
                                    </button>
                                    <button type="button" class="segmento-btn boton-preferencia" data-pref-tema="oscuro">
                                        <i class="icono ico-luna"></i><span>Oscuro</span>
                                    </button>
                                    <button type="button" class="segmento-btn boton-preferencia" data-pref-tema="auto">
                                        <i class="icono ico-contraste"></i><span>Auto</span>
                                    </button>
                                </div>
                            </div>

                            <div class="bloque-segmentos">
                                <span class="etiqueta-campo">Color principal</span>
                                <div class="hilera-colores">
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="azul" style="--muestra:#2563eb;" title="Azul"></button>
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="esmeralda" style="--muestra:#059669;" title="Verde"></button>
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="cian" style="--muestra:#0284c7;" title="Celeste"></button>
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="violeta" style="--muestra:#4f46e5;" title="Índigo"></button>
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="coral" style="--muestra:#e11d48;" title="Rojo"></button>
                                    <button type="button" class="muestra-color boton-preferencia" data-pref-acento="dorado" style="--muestra:#475569;" title="Gris"></button>
                                    <input type="color" id="campoColorPersonalizado" class="selector-color-libre" value="#2563eb" title="Elegir otro color">
                                </div>
                            </div>

                            <div class="bloque-segmentos">
                                <div class="caja-flex justificar-extremos">
                                    <span class="etiqueta-campo">Tamaño de letra y botones</span>
                                    <strong id="etiquetaEscalaPorcentaje" class="texto-primario">100%</strong>
                                </div>
                                <input type="range" id="deslizadorEscalaTexto" class="barra-rango" min="85" max="125" step="5" value="100">
                            </div>

                            <label class="fila-interruptor" for="casillaAltoContraste">
                                <div>
                                    <strong>Alto contraste</strong>
                                    <small>Bordes más nítidos para ver mejor en clase</small>
                                </div>
                                <input type="checkbox" id="casillaAltoContraste" class="casilla-marca">
                            </label>

                            <label class="fila-interruptor" for="casillaReducirAnim">
                                <div>
                                    <strong>Sin animaciones</strong>
                                    <small>Cambios de pantalla instantáneos</small>
                                </div>
                                <input type="checkbox" id="casillaReducirAnim" class="casilla-marca">
                            </label>

                            <button type="button" id="botonRestablecerApariencia" class="boton boton-sutil boton-chico margen-arriba-2">
                                Volver al diseño original
                            </button>
                        </div>

                        <div class="ficha-equipo">
                            <h3 class="subtitulo-ficha">Mi cuenta</h3>
                            <div class="ficha-usuario-resumen">
                                <div>
                                    <strong id="perfilUsuarioTxt">--</strong>
                                    <span id="perfilRolTxt">Cuenta</span>
                                </div>
                                <span id="perfilRolInsignia" class="chip-marca">--</span>
                            </div>

                            <form id="formularioPerfilNombre" class="margen-arriba-3">
                                <label for="campoPerfilNombre" class="etiqueta-campo">Nombre visible</label>
                                <div class="caja-flex separacion-2">
                                    <input type="text" class="campo-texto" id="campoPerfilNombre" required maxlength="100">
                                    <button type="submit" class="boton boton-primario">Guardar</button>
                                </div>
                            </form>

                            <form id="formularioPerfilClave" class="borde-arriba relleno-arriba-3 margen-arriba-3">
                                <span class="etiqueta-campo">Cambiar contraseña</span>
                                <input type="password" class="campo-texto margen-abajo-2" id="campoClaveActual" required placeholder="Contraseña actual">
                                <div class="grilla-2-botones margen-abajo-2">
                                    <input type="password" class="campo-texto" id="campoClaveNueva" required minlength="4" placeholder="Nueva contraseña">
                                    <input type="password" class="campo-texto" id="campoClaveConfirmar" required minlength="4" placeholder="Repetir contraseña">
                                </div>
                                <button type="submit" class="boton boton-primario boton-chico">Actualizar contraseña</button>
                            </form>

                            <div class="borde-arriba relleno-arriba-3 margen-arriba-3 ocultar-en-apk">
                                <span class="etiqueta-campo">Instalar en el celular</span>
                                <div class="grilla-2-botones">
                                    <button type="button" class="boton boton-sutil boton-instalar-pwa" style="display:none;">
                                        <i class="icono ico-mas-circulo"></i><span>Acceso directo</span>
                                    </button>
                                    <a href="/ControlAula.apk" download="ControlAula.apk" class="boton boton-sutil">
                                        <i class="icono ico-telefono"></i><span>Descargar App Android</span>
                                    </a>
                                </div>
                            </div>
                        </div>
                    </div>
                </section>

            </main>
        </div>

        <!-- ===============================================================
             3. BARRA INFERIOR MOVIL (< 860px - MAXIMO 5 PESTAÑAS COMODAS)
             =============================================================== -->
        <nav class="barra-inferior-movil" aria-label="Navegación móvil">
            <button type="button" class="tab-movil solo-admin" data-ir-vista="vista-espacios" style="display:none;">
                <i class="icono ico-edificio"></i>
                <span>Espacios</span>
            </button>
            <button type="button" class="tab-movil activo" data-ir-vista="vista-aula">
                <i class="icono ico-casa"></i>
                <span>Aula</span>
            </button>
            <button type="button" class="tab-movil solo-aula" data-ir-vista="vista-gestos" style="display:none;">
                <i class="icono ico-telefono"></i>
                <span>Gestos</span>
            </button>
            <button type="button" class="tab-movil solo-aula" data-ir-vista="vista-ajustes" style="display:none;">
                <i class="icono ico-engranaje"></i>
                <span>Ajustes</span>
            </button>

            <button type="button" class="tab-movil solo-admin" data-ir-vista="vista-infrarrojo" style="display:none;">
                <i class="icono ico-remoto"></i>
                <span>Controles</span>
            </button>
            <button type="button" class="tab-movil solo-admin" data-ir-vista="vista-horarios" style="display:none;">
                <i class="icono ico-reloj"></i>
                <span>Horarios</span>
            </button>
            <button type="button" class="tab-movil solo-admin" data-ir-vista="vista-sistema" style="display:none;">
                <i class="icono ico-registro"></i>
                <span>Más</span>
            </button>
        </nav>

    </div>

    <!-- ===================================================================
         4. MODALES LIMPIOS PARA CREACION, EDICION Y APAGADO SELECTIVO
         =================================================================== -->

    <!-- Modal A: Alta / Edicion / Suspension / Eliminacion de Espacio -->
    <div id="modalEspacio" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja">
            <div class="modal-encabezado">
                <h3 id="tituloFormularioAula">Agregar espacio</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalEspacio" aria-label="Cerrar"></button>
            </div>
            <form id="formularioAula" class="modal-cuerpo">
                <input type="hidden" id="campoAulaId" value="0">
                <div class="campo-bloque">
                    <label for="aulaNombre" class="etiqueta-campo">Nombre del salón (también sirve como usuario)</label>
                    <input type="text" class="campo-texto" id="aulaNombre" placeholder="Ej. Aula 102, Laboratorio 2" required>
                </div>
                <div class="grilla-2-botones">
                    <div class="campo-bloque">
                        <label for="aulaTipo" class="etiqueta-campo">Categoría</label>
                        <select id="aulaTipo" class="campo-selector" required></select>
                    </div>
                    <div class="campo-bloque">
                        <label for="aulaClave" id="etiquetaAulaClave" class="etiqueta-campo">Contraseña</label>
                        <input type="password" class="campo-texto" id="aulaClave" placeholder="Vacío usa aula123">
                    </div>
                </div>
                <div class="grilla-2-botones">
                    <div class="campo-bloque">
                        <label for="aulaPerfilAire" class="etiqueta-campo">Marca de aire</label>
                        <select id="aulaPerfilAire" class="campo-selector"></select>
                    </div>
                    <div class="campo-bloque">
                        <label for="aulaPerfilProy" class="etiqueta-campo">Marca de proyector</label>
                        <select id="aulaPerfilProy" class="campo-selector"></select>
                    </div>
                </div>

                <!-- Acciones secundarias solo al editar un espacio existente -->
                <div id="accionesSecundariasEspacio" class="acciones-secundarias-modal" style="display:none;">
                    <button type="button" id="botonToggleEspacioModal" class="boton boton-sutil boton-chico">Suspender salón</button>
                    <button type="button" id="botonEliminarEspacioModal" class="boton boton-sutil boton-chico texto-peligro">Eliminar salón</button>
                </div>

                <div class="modal-acciones">
                    <button type="button" class="boton boton-sutil" data-cerrar-modal="modalEspacio">Cancelar</button>
                    <button type="submit" class="boton boton-primario" id="textoBotonGuardarAula">Guardar</button>
                </div>
            </form>
        </div>
    </div>

    <!-- Modal A2: Apagado selectivo por servicio -->
    <div id="modalApagadoSelectivo" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja">
            <div class="modal-encabezado">
                <h3>Apagar en toda la escuela</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalApagadoSelectivo" aria-label="Cerrar"></button>
            </div>
            <div class="modal-cuerpo">
                <p class="texto-secundario texto-chico margen-abajo-3">Elegí qué querés apagar en todos los salones activos:</p>
                <div class="lista-acciones-apagado">
                    <button type="button" class="boton boton-sutil ancho-100 boton-apagar-servicio" data-servicio="luces">Apagar solo las luces</button>
                    <button type="button" class="boton boton-sutil ancho-100 boton-apagar-servicio" data-servicio="aire">Apagar solo los aires acondicionados</button>
                    <button type="button" class="boton boton-sutil ancho-100 boton-apagar-servicio" data-servicio="proyector">Apagar solo los proyectores</button>
                </div>
            </div>
        </div>
    </div>

    <!-- Modal B: Categorias de Espacio -->
    <div id="modalTipos" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja">
            <div class="modal-encabezado">
                <h3>Categorías de Espacio</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalTipos" aria-label="Cerrar"></button>
            </div>
            <div class="modal-cuerpo">
                <div id="listaTiposEspacio" class="chips-categorias margen-abajo-3"></div>
                <form id="formularioTipoEspacio" class="borde-arriba relleno-arriba-3">
                    <label for="nuevoTipoNombre" class="etiqueta-campo">Nueva categoría</label>
                    <div class="caja-flex separacion-2">
                        <input type="text" class="campo-texto" id="nuevoTipoNombre" placeholder="Ej. Biblioteca, SUM..." required maxlength="60">
                        <select id="nuevoTipoIcono" class="campo-selector" style="max-width:140px;">
                            <option value="ico-puerta">Aula</option>
                            <option value="ico-procesador">Laboratorio</option>
                            <option value="ico-herramientas">Taller</option>
                            <option value="ico-personas">SUM</option>
                            <option value="ico-libro">Biblioteca</option>
                            <option value="ico-edificio">Sector</option>
                        </select>
                        <button type="submit" class="boton boton-primario">Agregar</button>
                    </div>
                </form>
            </div>
        </div>
    </div>

    <!-- Modal C: Agregar o copiar control remoto de una nueva marca -->
    <div id="modalPerfilIr" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja modal-ancho">
            <div class="modal-encabezado">
                <h3 id="tituloModalPerfilIr">Agregar marca de equipo</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalPerfilIr" aria-label="Cerrar"></button>
            </div>
            <form id="formularioPerfilIr" class="modal-cuerpo">
                <input type="hidden" id="irPerfilId" value="0">

                <div class="campo-bloque">
                    <span class="etiqueta-campo">Tipo de equipo</span>
                    <input type="hidden" id="irCategoria" value="aire">
                    <div class="selector-tipo-equipo" role="radiogroup" aria-label="Tipo de equipo">
                        <button type="button" class="opcion-tipo-equipo activo" data-cat-ir="aire" aria-pressed="true">
                            <span class="opcion-tipo-icono"><i class="icono ico-viento"></i></span>
                            <span class="opcion-tipo-txt">
                                <strong>Aire acondicionado</strong>
                                <small>Encender y apagar</small>
                            </span>
                        </button>
                        <button type="button" class="opcion-tipo-equipo" data-cat-ir="proyector" aria-pressed="false">
                            <span class="opcion-tipo-icono"><i class="icono ico-proyector"></i></span>
                            <span class="opcion-tipo-txt">
                                <strong>Proyector / TV</strong>
                                <small>Encendido, cable y volumen</small>
                            </span>
                        </button>
                    </div>
                </div>

                <div class="campo-bloque">
                    <label for="irNombre" class="etiqueta-campo">Marca y modelo</label>
                    <input type="text" id="irNombre" class="campo-texto" placeholder="Ej. LG Inverter, Philips, BenQ" required maxlength="50">
                </div>

                <div id="bannerEscuchaIr" class="banner-escucha-ir" style="display:none;">
                    <span class="punto-grabando"></span>
                    <span id="textoBannerEscuchaIr">Apuntá el control remoto a la caja del aula y presioná el botón ahora...</span>
                    <button type="button" id="botonCancelarEscuchaIr" class="boton boton-sutil boton-chico">Cancelar</button>
                </div>

                <div class="tabla-comandos-ir" id="contenedorCamposHexIr">
                    <div class="fila-comando-ir">
                        <label for="irHexPrender">Encender</label>
                        <input type="text" id="irHexPrender" class="campo-texto campo-chico codigo-mono" placeholder="Tocar Copiar botón o escribir código">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexPrender">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexPrender">Probar</button>
                    </div>
                    <div class="fila-comando-ir">
                        <label for="irHexApagar">Apagar</label>
                        <input type="text" id="irHexApagar" class="campo-texto campo-chico codigo-mono" placeholder="Tocar Copiar botón o escribir código">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexApagar">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexApagar">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexExtra1">HDMI 1</label>
                        <input type="text" id="irHexExtra1" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexExtra1">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexExtra1">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexExtra2">HDMI 2</label>
                        <input type="text" id="irHexExtra2" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexExtra2">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexExtra2">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexExtra3">VGA</label>
                        <input type="text" id="irHexExtra3" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexExtra3">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexExtra3">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexExtra4">Congelar imagen</label>
                        <input type="text" id="irHexExtra4" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexExtra4">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexExtra4">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexExtra5">Pantalla negra</label>
                        <input type="text" id="irHexExtra5" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexExtra5">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexExtra5">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexVolMas">Subir volumen</label>
                        <input type="text" id="irHexVolMas" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexVolMas">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexVolMas">Probar</button>
                    </div>
                    <div class="fila-comando-ir fila-solo-proy" style="display:none;">
                        <label for="irHexVolMenos">Bajar volumen</label>
                        <input type="text" id="irHexVolMenos" class="campo-texto campo-chico codigo-mono" placeholder="0x...">
                        <button type="button" class="boton boton-sutil boton-chico btn-capturar-ir" data-campo="irHexVolMenos">Copiar botón</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-ir" data-campo="irHexVolMenos">Probar</button>
                    </div>
                </div>

                <!-- Opciones tecnicas plegadas por defecto para no abrumar a usuarios no tecnicos -->
                <details class="detalles-avanzados-ir">
                    <summary>Opciones técnicas avanzadas (opcional)</summary>
                    <div class="fila-opciones-ir margen-arriba-2">
                        <div class="campo-inline">
                            <label for="irProtocolo">Señal:</label>
                            <select id="irProtocolo" class="campo-selector selector-chico">
                                <option value="NEC">NEC</option>
                                <option value="EPSON_NEC">EPSON</option>
                                <option value="COOLIX">COOLIX</option>
                                <option value="SAMSUNG">SAMSUNG</option>
                                <option value="LG">LG</option>
                                <option value="SONY">SONY</option>
                                <option value="PANASONIC">PANASONIC</option>
                                <option value="MIDEA">MIDEA</option>
                                <option value="JVC">JVC</option>
                                <option value="SHARP">SHARP</option>
                                <option value="RC5">RC5</option>
                                <option value="RC6">RC6</option>
                            </select>
                        </div>
                        <div class="campo-inline">
                            <label for="irBits">Bits:</label>
                            <input type="number" id="irBits" class="campo-texto campo-chico" style="width:70px;" min="8" max="64" value="32">
                        </div>
                        <input type="hidden" id="irHexPreambulo" value="">
                        <label id="opcionDoblePulso" class="casilla-en-linea" style="display:none;">
                            <input type="checkbox" id="irDoblePulso" class="casilla-marca" checked>
                            <span>Confirmar apagado (2 pulsos)</span>
                        </label>
                        <input type="checkbox" id="irNativoCoolix" style="display:none;">
                    </div>
                </details>

                <div class="modal-acciones">
                    <button type="button" class="boton boton-sutil" data-cerrar-modal="modalPerfilIr">Cancelar</button>
                    <button type="submit" class="boton boton-primario">Guardar marca</button>
                </div>
            </form>
        </div>
    </div>

    <!-- Modal D: Nueva Regla Horaria -->
    <div id="modalHorario" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja">
            <div class="modal-encabezado">
                <h3>Programar horario de apagado</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalHorario" aria-label="Cerrar"></button>
            </div>
            <form id="formularioHorario" class="modal-cuerpo">
                <div class="campo-bloque">
                    <label for="horarioNombre" class="etiqueta-campo">Nombre</label>
                    <input type="text" class="campo-texto" id="horarioNombre" placeholder="Ej. Fin Turno Tarde" required maxlength="100">
                </div>
                <div class="grilla-2-botones">
                    <div class="campo-bloque">
                        <label for="horarioHora" class="etiqueta-campo">Hora</label>
                        <input type="time" class="campo-texto" id="horarioHora" value="18:30" required>
                    </div>
                    <div class="campo-bloque">
                        <label for="horarioDias" class="etiqueta-campo">Días</label>
                        <select id="horarioDias" class="campo-selector">
                            <option value="1,2,3,4,5" selected>Lunes a Viernes</option>
                            <option value="1,2,3,4,5,6">Lunes a Sábado</option>
                            <option value="1,2,3,4,5,6,7">Todos los días</option>
                        </select>
                    </div>
                </div>
                <div class="campo-bloque">
                    <label for="horarioAccion" class="etiqueta-campo">Qué apagar</label>
                    <select id="horarioAccion" class="campo-selector">
                        <option value="todo" selected>Todo (Luces, Aire y Proyector)</option>
                        <option value="luces">Solo luces</option>
                        <option value="aire">Solo aires acondicionados</option>
                        <option value="proyector">Solo proyectores</option>
                    </select>
                </div>
                <div class="modal-acciones">
                    <button type="button" class="boton boton-sutil" data-cerrar-modal="modalHorario">Cancelar</button>
                    <button type="submit" class="boton boton-primario">Guardar horario</button>
                </div>
            </form>
        </div>
    </div>

    <!-- Modal E: Nuevo / Editar Administrador -->
    <div id="modalAdmin" class="modal-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja">
            <div class="modal-encabezado">
                <h3 id="tituloFormularioUsuario">Agregar administrador</h3>
                <button type="button" class="boton-cerrar" data-cerrar-modal="modalAdmin" aria-label="Cerrar"></button>
            </div>
            <form id="formularioUsuario" class="modal-cuerpo">
                <input type="hidden" id="usrId" value="0">
                <input type="hidden" id="usrRol" value="admin">
                <div class="campo-bloque">
                    <label for="usrUsuario" class="etiqueta-campo">Usuario</label>
                    <input type="text" class="campo-texto" id="usrUsuario" placeholder="Ej. regencia, direccion" required pattern="[a-zA-Z0-9_.\-]{3,50}">
                </div>
                <div class="campo-bloque">
                    <label for="usrNombre" class="etiqueta-campo">Nombre y cargo</label>
                    <input type="text" class="campo-texto" id="usrNombre" placeholder="Ej. Dirección Turno Mañana" required>
                </div>
                <div class="campo-bloque">
                    <label for="usrClave" id="etiquetaUsrClave" class="etiqueta-campo">Contraseña</label>
                    <input type="password" class="campo-texto" id="usrClave" placeholder="Mínimo 4 caracteres">
                </div>
                <div class="modal-acciones">
                    <button type="button" class="boton boton-sutil" data-cerrar-modal="modalAdmin">Cancelar</button>
                    <button type="submit" class="boton boton-primario" id="textoBotonGuardarUsuario">Guardar</button>
                </div>
            </form>
        </div>
    </div>

    <!-- Modal F: Confirmacion personalizada (reemplaza confirm() nativo del navegador) -->
    <div id="modalConfirmacion" class="modal-fondo modal-confirmacion-fondo" role="dialog" aria-modal="true" aria-hidden="true">
        <div class="modal-caja modal-confirmacion-caja">
            <div class="modal-cuerpo confirmacion-cuerpo">
                <div id="confirmacionIcono" class="confirmacion-icono">
                    <i class="icono ico-encendido"></i>
                </div>
                <h3 id="confirmacionTitulo" class="confirmacion-titulo">Confirmar acción</h3>
                <p id="confirmacionMensaje" class="confirmacion-mensaje">¿Estás seguro de continuar?</p>
                <div class="confirmacion-acciones">
                    <button type="button" id="botonConfirmarCancelar" class="boton boton-sutil">Cancelar</button>
                    <button type="button" id="botonConfirmarAceptar" class="boton boton-primario">Confirmar</button>
                </div>
            </div>
        </div>
    </div>

    <div id="contenedorAvisos" class="contenedor-avisos" aria-live="polite"></div>

    <script src="assets/js/panel.js"></script>
</body>
</html>
