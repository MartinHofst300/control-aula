/**
 * =============================================================================
 * LOGICA PRINCIPAL DEL PANEL WEB - CONTROL DE AULA (ESP32 AUTONOMO)
 * =============================================================================
 * Responsabilidades principales:
 *  1. Gestion de preferencias visuales y de accesibilidad (tema, color, escala).
 *  2. Control en tiempo real de luces (rele), aire acondicionado (IR) y proyector (IR).
 *  3. Ejecucion de escenas rapidas de 1 clic (Modo Proyeccion, Iniciar Clase, Cerrar Aula).
 *  4. Sincronizacion periodica con la API local del ESP32 (/api/estado.php).
 *  5. Modulo de administracion (tablero multi-aula, tipos de espacio, horarios
 *     automaticos, gestion de administradores y registro de eventos en CSV).
 *  6. Edicion de perfil personal y cambio de contrasena.
 * =============================================================================
 */

(function () {
    'use strict';

    // -------------------------------------------------------------------------
    // 1. METADATOS DE SESION Y REFERENCIAS A ELEMENTOS DEL DOCUMENTO (DOM)
    // -------------------------------------------------------------------------
    const tokenCsrf = document.querySelector('meta[name="token-csrf"]')?.getAttribute('content') || '';
    const rolUsuario = document.querySelector('meta[name="rol-usuario"]')?.getAttribute('content') || 'aula';
    const idUsuarioActual = parseInt(document.querySelector('meta[name="id-usuario"]')?.getAttribute('content') || '0', 10);
    const esAdmin = (rolUsuario === 'admin');

    // Selector de aula en cabecera y elementos del tablero multi-aula
    const selectorAulaCabecera = document.getElementById('selectorAulaCabecera');
    const grillaTableroAulas = document.getElementById('grillaTableroAulas');
    const avisoTableroAulas = document.getElementById('avisoTableroAulas');
    const botonApagarTodasAulas = document.getElementById('botonApagarTodasAulas');

    // Tabla y formulario de alta/edicion de espacios fisicos
    const cuerpoTablaAulas = document.getElementById('cuerpoTablaAulas');
    const formularioAula = document.getElementById('formularioAula');
    const avisoFormularioAula = document.getElementById('avisoFormularioAula');
    const botonLimpiarFormularioAula = document.getElementById('botonLimpiarFormularioAula');
    const tituloFormularioAula = document.getElementById('tituloFormularioAula');
    const textoBotonGuardarAula = document.getElementById('textoBotonGuardarAula');
    const campoAulaId = document.getElementById('campoAulaId');
    const aulaNombre = document.getElementById('aulaNombre');
    const aulaTipo = document.getElementById('aulaTipo');
    const aulaClave = document.getElementById('aulaClave');
    const etiquetaAulaClave = document.getElementById('etiquetaAulaClave');

    // Aula actualmente seleccionada (si no es admin, queda fija en su aula de sesion)
    let aulaActualId = parseInt(localStorage.getItem('control_aula_activa_id') || '1', 10);
    if (window.AULA_SESION_ID && (rolUsuario === 'aula' || !esAdmin)) {
        aulaActualId = parseInt(window.AULA_SESION_ID, 10);
    }
    let listaAulas = [];

    // Indicadores de cabecera y estado de conexion
    const insigniaConexion = document.getElementById('insigniaConexion');
    const textoConexion = document.getElementById('textoConexion');

    // Escenas rapidas
    const avisoEscenas = document.getElementById('avisoEscenas');
    const descIniciarClase = document.getElementById('descIniciarClase');

    // Controles de iluminacion (rele en GPIO 26)
    const pastillaLuces = document.getElementById('pastillaLuces');
    const iconoLuces = document.getElementById('iconoLuces');
    const botonLucesEncender = document.getElementById('botonLucesEncender');
    const botonLucesApagar = document.getElementById('botonLucesApagar');

    // Controles de aire acondicionado (emisor infrarrojo GPIO 18)
    const pastillaAire = document.getElementById('pastillaAire');
    const iconoAire = document.getElementById('iconoAire');
    const colaAireInfo = document.getElementById('colaAireInfo');
    const botonAireEncender = document.getElementById('botonAireEncender');
    const botonAireApagar = document.getElementById('botonAireApagar');

    // Controles del proyector multimedia (protocolo Epson NEC por IR)
    const pastillaProyector = document.getElementById('pastillaProyector');
    const iconoProyector = document.getElementById('iconoProyector');
    const colaProyectorInfo = document.getElementById('colaProyectorInfo');
    const botonProyectorEncender = document.getElementById('botonProyectorEncender');
    const botonProyectorApagar = document.getElementById('botonProyectorApagar');
    const etiquetaProyFuente = document.getElementById('etiquetaProyFuente');
    const botonProyCongelar = document.getElementById('botonProyCongelar');
    const botonProySilenciarPantalla = document.getElementById('botonProySilenciarPantalla');
    const textoVolumenProy = document.getElementById('textoVolumenProy');
    const botonProyVolMenos = document.getElementById('botonProyVolMenos');
    const botonProyVolSilencio = document.getElementById('botonProyVolSilencio');
    const botonProyVolMas = document.getElementById('botonProyVolMas');
    const deslizadorProyVol = document.getElementById('deslizadorProyVol');
    let volumenPrevioProyector = 50;
    let temporizadorVolumen = null;

    // Panel desplegable y pestanas de administracion
    const botonAlternarPanelAdmin = document.getElementById('botonAlternarPanelAdmin');
    const contenedorAdminTecnico = document.getElementById('contenedorAdminTecnico');
    const textoAlternarAdmin = document.getElementById('textoAlternarAdmin');
    const botonesPestana = document.querySelectorAll('.boton-pestana');
    const contenidosPestana = document.querySelectorAll('.contenido-pestana');

    // Tablas y formularios de usuarios administradores y registro de eventos
    const cuerpoTablaUsuarios = document.getElementById('cuerpoTablaUsuarios');
    const formularioUsuario = document.getElementById('formularioUsuario');
    const avisoFormularioUsuario = document.getElementById('avisoFormularioUsuario');
    const botonLimpiarFormularioUsuario = document.getElementById('botonLimpiarFormularioUsuario');
    const tituloFormularioUsuario = document.getElementById('tituloFormularioUsuario');
    const textoBotonGuardarUsuario = document.getElementById('textoBotonGuardarUsuario');
    const etiquetaUsrClave = document.getElementById('etiquetaUsrClave');
    const cuerpoTablaRegistro = document.getElementById('cuerpoTablaRegistro');

    // Ventana modal del centro de configuracion
    const ventanaConfigApariencia = document.getElementById('ventanaConfigApariencia');
    const botonAbrirConfig = document.getElementById('botonAbrirConfig');
    const botonCerrarConfig = document.getElementById('botonCerrarConfig');
    const botonCerrarConfigPie = document.getElementById('botonCerrarConfigPie');
    const botonRestablecerApariencia = document.getElementById('botonRestablecerApariencia');
    const campoColorPersonalizado = document.getElementById('campoColorPersonalizado');
    const botonAplicarColorPersonalizado = document.getElementById('botonAplicarColorPersonalizado');
    const deslizadorEscalaTexto = document.getElementById('deslizadorEscalaTexto');
    const etiquetaEscalaPorcentaje = document.getElementById('etiquetaEscalaPorcentaje');
    const casillaAltoContraste = document.getElementById('casillaAltoContraste');
    const casillaReducirAnim = document.getElementById('casillaReducirAnim');

    // Formularios de perfil personal y cambio de contrasena
    const formularioPerfilNombre = document.getElementById('formularioPerfilNombre');
    const campoPerfilNombre = document.getElementById('campoPerfilNombre');
    const avisoPerfilNombre = document.getElementById('avisoPerfilNombre');
    const formularioPerfilClave = document.getElementById('formularioPerfilClave');
    const avisoPerfilClave = document.getElementById('avisoPerfilClave');

    // Estado sincronizado en memoria de luces, aire acondicionado y proyector
    let estadoLucesActual = false;
    let estadoAire = {
        encendido: false,
        temp: 24,
        modo: 'frio',
        ventilador: 'auto',
        oscilacion: true
    };

    let estadoProyector = {
        encendido: false,
        fuente: 'hdmi1',
        congelado: false,
        pantallaNegra: false,
        volumen: 50
    };

    let actualizacionEnCurso = false;
    let temporizadorConsulta = null;
    let contextoAudio = null;

    // -------------------------------------------------------------------------
    // 2. GENERADOR DE TONO SONORO SUAVE (WEB AUDIO API SIN ARCHIVOS EXTERNOS)
    // -------------------------------------------------------------------------
    function emitirTonoConfirmacion(frecuencia = 780, duracionMs = 55) {
        if (!preferenciasActuales || !preferenciasActuales.sonidoTono) return;
        try {
            const ClaseAudio = window.AudioContext || window.webkitAudioContext;
            if (!ClaseAudio) return;
            if (!contextoAudio) {
                contextoAudio = new ClaseAudio();
            }
            if (contextoAudio.state === 'suspended') {
                contextoAudio.resume();
            }
            const oscilador = contextoAudio.createOscillator();
            const ganancia = contextoAudio.createGain();
            oscilador.type = 'sine';
            oscilador.frequency.setValueAtTime(frecuencia, contextoAudio.currentTime);
            ganancia.gain.setValueAtTime(0.06, contextoAudio.currentTime);
            ganancia.gain.exponentialRampToValueAtTime(0.001, contextoAudio.currentTime + duracionMs / 1000);
            oscilador.connect(ganancia);
            ganancia.connect(contextoAudio.destination);
            oscilador.start();
            oscilador.stop(contextoAudio.currentTime + duracionMs / 1000);
        } catch (e) {
            // Se ignora si el navegador bloquea el audio antes de la primera interaccion
        }
    }

    // -------------------------------------------------------------------------
    // 3. GESTION DE PREFERENCIAS VISUALES Y ACCESIBILIDAD
    // -------------------------------------------------------------------------
    const CLAVE_PREFERENCIAS = 'control_aula_prefs_v3';
    const PREFERENCIAS_DEFECTO = {
        tema: 'claro',                // 'claro' | 'oscuro' | 'auto'
        acento: 'azul',               // 'azul' | 'esmeralda' | 'cian' | 'violeta' | 'coral' | 'dorado' | 'personalizado'
        colorPersonalizado: '#0d6efd',
        fuente: 'sans',               // 'sans' | 'serif' | 'mono'
        escalaPct: 100,               // 85 a 130 por ciento
        densidad: 'comoda',           // 'comoda' | 'compacta'
        altoContraste: false,
        reducirAnimaciones: false,
        unidadTemp: 'C',              // 'C' (Celsius) | 'F' (Fahrenheit)
        prefAireTemp: 24,
        prefAireModo: 'frio',
        confirmarApagado: true,
        sonidoTono: true,
        intervaloSync: 3000           // Milisegundos entre consultas de estado
    };

    // Convierte grados Celsius a la unidad elegida por el usuario
    function formatearTemperatura(tempCelsius) {
        const gradosC = parseInt(tempCelsius, 10) || 24;
        const unidad = (preferenciasActuales && preferenciasActuales.unidadTemp === 'F') ? 'F' : 'C';
        if (unidad === 'F') {
            const gradosF = Math.round((gradosC * 9) / 5 + 32);
            return `${gradosF}°F`;
        }
        return `${gradosC}°C`;
    }

    // Limpia sufijos heredados en el nombre del espacio
    function limpiarNombreAula(nombre) {
        if (!nombre) return 'Aula 101';
        return String(nombre).replace(/\s*-\s*General/i, '').trim();
    }

    // Lee y valida las preferencias combinando el ESP32 y el almacenamiento local
    function obtenerPreferencias() {
        try {
            const local = JSON.parse(localStorage.getItem(CLAVE_PREFERENCIAS) || localStorage.getItem('control_aula_prefs_bs5') || '{}');
            const servidor = (typeof window.PREFS_SERVIDOR_DB === 'object' && window.PREFS_SERVIDOR_DB !== null)
                ? window.PREFS_SERVIDOR_DB : {};
            const guardado = Object.assign({}, servidor, local);

            // Compatibilidad con claves anteriores ('custom' -> 'personalizado')
            let acento = guardado.acento || PREFERENCIAS_DEFECTO.acento;
            if (acento === 'custom') acento = 'personalizado';
            const colorPers = guardado.colorPersonalizado || guardado.colorCustom || PREFERENCIAS_DEFECTO.colorPersonalizado;

            let modoPref = guardado.prefAireModo || PREFERENCIAS_DEFECTO.prefAireModo;
            if (modoPref === 'deshumidificador') modoPref = 'seco';
            const unidadCruda = String(guardado.unidadTemp || PREFERENCIAS_DEFECTO.unidadTemp).toUpperCase();

            return {
                tema: ['oscuro', 'claro', 'auto'].includes(guardado.tema) ? guardado.tema : PREFERENCIAS_DEFECTO.tema,
                acento: ['dorado', 'azul', 'esmeralda', 'violeta', 'coral', 'cian', 'personalizado'].includes(acento)
                    ? acento : PREFERENCIAS_DEFECTO.acento,
                colorPersonalizado: /^#[0-9a-fA-F]{6}$/.test(colorPers)
                    ? colorPers : PREFERENCIAS_DEFECTO.colorPersonalizado,
                fuente: ['sans', 'serif', 'mono'].includes(guardado.fuente) ? guardado.fuente : PREFERENCIAS_DEFECTO.fuente,
                escalaPct: Math.max(85, Math.min(130, parseInt(guardado.escalaPct, 10) || PREFERENCIAS_DEFECTO.escalaPct)),
                densidad: ['comoda', 'compacta'].includes(guardado.densidad) ? guardado.densidad : PREFERENCIAS_DEFECTO.densidad,
                altoContraste: Boolean(guardado.altoContraste),
                reducirAnimaciones: Boolean(guardado.reducirAnimaciones),
                unidadTemp: ['C', 'F'].includes(unidadCruda) ? unidadCruda : PREFERENCIAS_DEFECTO.unidadTemp,
                prefAireTemp: Math.max(16, Math.min(30, parseInt(guardado.prefAireTemp, 10) || PREFERENCIAS_DEFECTO.prefAireTemp)),
                prefAireModo: ['frio', 'calor', 'auto', 'ventilacion', 'seco'].includes(modoPref)
                    ? modoPref : PREFERENCIAS_DEFECTO.prefAireModo,
                confirmarApagado: guardado.confirmarApagado !== undefined ? Boolean(guardado.confirmarApagado) : PREFERENCIAS_DEFECTO.confirmarApagado,
                sonidoTono: guardado.sonidoTono !== undefined
                    ? Boolean(guardado.sonidoTono)
                    : (guardado.sonidoBeep !== undefined ? Boolean(guardado.sonidoBeep) : PREFERENCIAS_DEFECTO.sonidoTono),
                intervaloSync: [3000, 5000, 10000].includes(parseInt(guardado.intervaloSync, 10))
                    ? parseInt(guardado.intervaloSync, 10) : PREFERENCIAS_DEFECTO.intervaloSync
            };
        } catch (e) {
            return { ...PREFERENCIAS_DEFECTO };
        }
    }

    // Guarda las preferencias del usuario en la memoria Flash del ESP32 (LittleFS)
    async function guardarPreferenciasEnEquipo(prefs, esRestablecer = false) {
        try {
            await fetch('api/preferencias.php', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'X-CSRF-Token': tokenCsrf
                },
                body: JSON.stringify({
                    reset: esRestablecer ? 1 : 0,
                    preferencias: prefs,
                    csrf_token: tokenCsrf
                })
            });
        } catch (err) {
            console.error('Error al guardar preferencias en el ESP32:', err);
        }
    }

    // Convierte un color hexadecimal (#rrggbb) a formato rgba() con transparencia
    function hexARgba(hex, opacidad) {
        const limpio = hex.replace('#', '');
        const r = parseInt(limpio.substring(0, 2), 16) || 13;
        const g = parseInt(limpio.substring(2, 4), 16) || 110;
        const b = parseInt(limpio.substring(4, 6), 16) || 253;
        return `rgba(${r}, ${g}, ${b}, ${opacidad})`;
    }

    // Aplica los atributos visuales al documento HTML y sincroniza los botones del modal
    function aplicarPreferencias(prefs, reiniciarTemporizador = false, guardarEnEquipo = true, esRestablecer = false) {
        const raiz = document.documentElement;

        // 1. Resolver tema claro, oscuro o automatico segun el sistema operativo
        let temaEfectivo = prefs.tema;
        if (temaEfectivo === 'auto') {
            temaEfectivo = (window.matchMedia && window.matchMedia('(prefers-color-scheme: light)').matches)
                ? 'claro' : 'oscuro';
        }
        raiz.setAttribute('data-tema', temaEfectivo);

        // 2. Aplicar paleta de color primario o color elegido manualmente
        raiz.setAttribute('data-acento', prefs.acento);
        if (prefs.acento === 'personalizado' && prefs.colorPersonalizado) {
            raiz.style.setProperty('--color-primario', prefs.colorPersonalizado);
            raiz.style.setProperty('--color-primario-hover', prefs.colorPersonalizado);
            raiz.style.setProperty('--color-primario-brillo', hexARgba(prefs.colorPersonalizado, 0.28));
            raiz.style.setProperty('--color-primario-fondo', hexARgba(prefs.colorPersonalizado, 0.15));
            raiz.style.setProperty('--borde-destacado', hexARgba(prefs.colorPersonalizado, 0.45));
            raiz.style.setProperty('--texto-destacado', prefs.colorPersonalizado);
        } else {
            raiz.style.removeProperty('--color-primario');
            raiz.style.removeProperty('--color-primario-hover');
            raiz.style.removeProperty('--color-primario-brillo');
            raiz.style.removeProperty('--color-primario-fondo');
            raiz.style.removeProperty('--borde-destacado');
            raiz.style.removeProperty('--texto-destacado');
        }

        // 3. Aplicar tipografia, escala, densidad y opciones de accesibilidad
        raiz.setAttribute('data-fuente', prefs.fuente);
        raiz.style.setProperty('--escala-interfaz', (prefs.escalaPct / 100).toFixed(2));
        raiz.setAttribute('data-densidad', prefs.densidad);
        raiz.setAttribute('data-contraste', prefs.altoContraste ? 'alto' : 'normal');
        raiz.setAttribute('data-movimiento', prefs.reducirAnimaciones ? 'reducido' : 'normal');

        // Persistir en almacenamiento local del navegador y en el ESP32
        try {
            localStorage.setItem(CLAVE_PREFERENCIAS, JSON.stringify(prefs));
        } catch (e) {}

        if (guardarEnEquipo) {
            guardarPreferenciasEnEquipo(prefs, esRestablecer);
        }

        // Marcar botones activos dentro de la ventana de configuracion
        document.querySelectorAll('[data-pref-tema]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-pref-tema') === prefs.tema);
        });
        document.querySelectorAll('[data-pref-acento]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-pref-acento') === prefs.acento);
        });
        document.querySelectorAll('[data-pref-fuente]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-pref-fuente') === prefs.fuente);
        });
        document.querySelectorAll('[data-pref-unidad-temp]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-pref-unidad-temp') === (prefs.unidadTemp || 'C'));
        });
        document.querySelectorAll('[data-pref-densidad]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-pref-densidad') === prefs.densidad);
        });

        if (campoColorPersonalizado) campoColorPersonalizado.value = prefs.colorPersonalizado;
        if (deslizadorEscalaTexto) deslizadorEscalaTexto.value = String(prefs.escalaPct);
        if (etiquetaEscalaPorcentaje) etiquetaEscalaPorcentaje.textContent = `${prefs.escalaPct}%`;
        if (casillaAltoContraste) casillaAltoContraste.checked = prefs.altoContraste;
        if (casillaReducirAnim) casillaReducirAnim.checked = prefs.reducirAnimaciones;

        // Actualizar descripcion dinamica de la escena "Iniciar Clase"
        if (descIniciarClase) {
            const mapaModos = {
                frio: 'Frío',
                calor: 'Calor',
                auto: 'Automático',
                ventilacion: 'Ventilación',
                seco: 'Deshumidificador'
            };
            const tempTxt = (prefs.unidadTemp === 'F')
                ? `${Math.round((prefs.prefAireTemp * 9) / 5 + 32)}°F`
                : `${prefs.prefAireTemp}°C`;
            descIniciarClase.textContent = `Enciende luces y aire en ${tempTxt} (${mapaModos[prefs.prefAireModo] || 'Frío'})`;
        }

        actualizarVistaAire();
        if (esAdmin && Array.isArray(listaAulas) && listaAulas.length > 0) {
            renderizarTableroAulas(listaAulas);
        }

        if (reiniciarTemporizador) {
            iniciarTemporizadorConsulta();
        }
    }

    let preferenciasActuales = obtenerPreferencias();
    aplicarPreferencias(preferenciasActuales, false, false);

    // Escuchar cambios de tema del sistema operativo cuando el modo es "auto"
    if (window.matchMedia) {
        const consultaTema = window.matchMedia('(prefers-color-scheme: light)');
        if (consultaTema.addEventListener) {
            consultaTema.addEventListener('change', () => {
                if (preferenciasActuales.tema === 'auto') {
                    aplicarPreferencias(preferenciasActuales, false, false);
                }
            });
        }
    }

    // Apertura y cierre de la ventana de configuracion
    if (botonAbrirConfig && ventanaConfigApariencia) {
        botonAbrirConfig.addEventListener('click', () => {
            emitirTonoConfirmacion(820, 45);
            ventanaConfigApariencia.classList.add('activo');
        });
    }

    function cerrarVentanaConfig() {
        if (ventanaConfigApariencia) {
            ventanaConfigApariencia.classList.remove('activo');
        }
    }

    if (botonCerrarConfig) botonCerrarConfig.addEventListener('click', cerrarVentanaConfig);
    if (botonCerrarConfigPie) botonCerrarConfigPie.addEventListener('click', cerrarVentanaConfig);
    if (ventanaConfigApariencia) {
        ventanaConfigApariencia.addEventListener('click', (evento) => {
            if (evento.target === ventanaConfigApariencia) cerrarVentanaConfig();
        });
    }

    // Cambio entre las pestanas del centro de configuracion
    document.querySelectorAll('[data-config-pestana]').forEach(boton => {
        boton.addEventListener('click', () => {
            const idDestino = boton.getAttribute('data-config-pestana');
            document.querySelectorAll('[data-config-pestana]').forEach(b => {
                b.classList.toggle('activo', b === boton);
            });
            document.querySelectorAll('.panel-pestana-config').forEach(panel => {
                panel.classList.toggle('activo', panel.id === idDestino);
            });
        });
    });

    // Eventos de los controles de Apariencia y Accesibilidad
    document.querySelectorAll('[data-pref-tema]').forEach(boton => {
        boton.addEventListener('click', () => {
            preferenciasActuales.tema = boton.getAttribute('data-pref-tema');
            aplicarPreferencias(preferenciasActuales);
        });
    });

    document.querySelectorAll('[data-pref-acento]').forEach(boton => {
        boton.addEventListener('click', () => {
            preferenciasActuales.acento = boton.getAttribute('data-pref-acento');
            aplicarPreferencias(preferenciasActuales);
        });
    });

    if (campoColorPersonalizado) {
        campoColorPersonalizado.addEventListener('input', () => {
            preferenciasActuales.colorPersonalizado = campoColorPersonalizado.value;
            preferenciasActuales.acento = 'personalizado';
            aplicarPreferencias(preferenciasActuales);
        });
    }

    if (botonAplicarColorPersonalizado && campoColorPersonalizado) {
        botonAplicarColorPersonalizado.addEventListener('click', () => {
            preferenciasActuales.colorPersonalizado = campoColorPersonalizado.value;
            preferenciasActuales.acento = 'personalizado';
            aplicarPreferencias(preferenciasActuales);
        });
    }

    document.querySelectorAll('[data-pref-fuente]').forEach(boton => {
        boton.addEventListener('click', () => {
            preferenciasActuales.fuente = boton.getAttribute('data-pref-fuente');
            aplicarPreferencias(preferenciasActuales);
        });
    });

    document.querySelectorAll('[data-pref-unidad-temp]').forEach(boton => {
        boton.addEventListener('click', () => {
            preferenciasActuales.unidadTemp = boton.getAttribute('data-pref-unidad-temp') || 'C';
            aplicarPreferencias(preferenciasActuales);
        });
    });

    if (deslizadorEscalaTexto) {
        deslizadorEscalaTexto.addEventListener('input', () => {
            preferenciasActuales.escalaPct = parseInt(deslizadorEscalaTexto.value, 10) || 100;
            aplicarPreferencias(preferenciasActuales);
        });
    }

    document.querySelectorAll('[data-pref-densidad]').forEach(boton => {
        boton.addEventListener('click', () => {
            preferenciasActuales.densidad = boton.getAttribute('data-pref-densidad');
            aplicarPreferencias(preferenciasActuales);
        });
    });

    if (casillaAltoContraste) {
        casillaAltoContraste.addEventListener('change', () => {
            preferenciasActuales.altoContraste = casillaAltoContraste.checked;
            aplicarPreferencias(preferenciasActuales);
        });
    }

    if (casillaReducirAnim) {
        casillaReducirAnim.addEventListener('change', () => {
            preferenciasActuales.reducirAnimaciones = casillaReducirAnim.checked;
            aplicarPreferencias(preferenciasActuales);
        });
    }

    if (botonRestablecerApariencia) {
        botonRestablecerApariencia.addEventListener('click', () => {
            preferenciasActuales = { ...PREFERENCIAS_DEFECTO };
            aplicarPreferencias(preferenciasActuales, true, true, true);
        });
    }

    // -------------------------------------------------------------------------
    // 4. FORMULARIOS DE PERFIL PERSONAL Y CAMBIO DE CONTRASENA
    // -------------------------------------------------------------------------
    if (formularioPerfilNombre) {
        formularioPerfilNombre.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            if (avisoPerfilNombre) {
                avisoPerfilNombre.textContent = '';
                avisoPerfilNombre.className = '';
            }
            const nuevoNombre = (campoPerfilNombre?.value || '').trim();
            if (!nuevoNombre) return;

            try {
                const respuesta = await fetch('api/perfil.php', {
                    method: 'POST',
                    headers: {
                        'Content-Type': 'application/json',
                        'X-CSRF-Token': tokenCsrf
                    },
                    body: JSON.stringify({
                        operacion: 'actualizar_perfil',
                        nombre_completo: nuevoNombre,
                        csrf_token: tokenCsrf
                    })
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    if (avisoPerfilNombre) {
                        avisoPerfilNombre.className = 'alerta alerta-exito';
                        avisoPerfilNombre.textContent = datos.mensaje || 'Nombre actualizado correctamente';
                    }
                    if (esAdmin) {
                        cargarUsuarios();
                        cargarRegistroEventos();
                    }
                } else if (avisoPerfilNombre) {
                    avisoPerfilNombre.className = 'alerta alerta-error';
                    avisoPerfilNombre.textContent = datos.error || 'No se pudo actualizar el nombre';
                }
            } catch (err) {
                if (avisoPerfilNombre) {
                    avisoPerfilNombre.className = 'alerta alerta-error';
                    avisoPerfilNombre.textContent = 'Error de conexión con el ESP32';
                }
            }
        });
    }

    if (formularioPerfilClave) {
        formularioPerfilClave.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            if (avisoPerfilClave) {
                avisoPerfilClave.textContent = '';
                avisoPerfilClave.className = '';
            }

            const claveActual = document.getElementById('campoClaveActual')?.value || '';
            const claveNueva = document.getElementById('campoClaveNueva')?.value || '';
            const claveConfirmar = document.getElementById('campoClaveConfirmar')?.value || '';

            try {
                const respuesta = await fetch('api/perfil.php', {
                    method: 'POST',
                    headers: {
                        'Content-Type': 'application/json',
                        'X-CSRF-Token': tokenCsrf
                    },
                    body: JSON.stringify({
                        operacion: 'cambiar_password',
                        password_actual: claveActual,
                        password_nueva: claveNueva,
                        password_confirmar: claveConfirmar,
                        csrf_token: tokenCsrf
                    })
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    formularioPerfilClave.reset();
                    if (avisoPerfilClave) {
                        avisoPerfilClave.className = 'alerta alerta-exito';
                        avisoPerfilClave.textContent = datos.mensaje || 'Contraseña actualizada correctamente';
                    }
                    if (esAdmin) cargarRegistroEventos();
                } else if (avisoPerfilClave) {
                    avisoPerfilClave.className = 'alerta alerta-error';
                    avisoPerfilClave.textContent = datos.error || 'No se pudo actualizar la contraseña';
                }
            } catch (err) {
                if (avisoPerfilClave) {
                    avisoPerfilClave.className = 'alerta alerta-error';
                    avisoPerfilClave.textContent = 'Error de conexión con el ESP32';
                }
            }
        });
    }

    // -------------------------------------------------------------------------
    // 5. SECCION COLAPSABLE DEL PANEL DE ADMINISTRACION
    // -------------------------------------------------------------------------
    if (botonAlternarPanelAdmin && contenedorAdminTecnico) {
        botonAlternarPanelAdmin.addEventListener('click', () => {
            const colapsado = contenedorAdminTecnico.classList.toggle('colapsado');
            botonAlternarPanelAdmin.setAttribute('aria-expanded', colapsado ? 'false' : 'true');
            if (textoAlternarAdmin) {
                textoAlternarAdmin.textContent = colapsado ? 'Mostrar herramientas' : 'Ocultar herramientas';
            }
        });
    }

    // -------------------------------------------------------------------------
    // 6. UTILIDADES DE FORMATO Y SEGURIDAD HTML
    // -------------------------------------------------------------------------
    function formatearFechaHora(cadenaFecha) {
        if (!cadenaFecha) return '--';
        const fecha = new Date(cadenaFecha.replace(' ', 'T'));
        if (isNaN(fecha.getTime())) return cadenaFecha;
        return fecha.toLocaleTimeString('es-AR', { hour: '2-digit', minute: '2-digit', second: '2-digit' });
    }

    // Evita inyeccion HTML escapando caracteres especiales antes de insertar texto
    function escaparHtml(texto) {
        if (!texto) return '';
        const contenedor = document.createElement('div');
        contenedor.textContent = texto;
        return contenedor.innerHTML;
    }

    // -------------------------------------------------------------------------
    // 7. ACTUALIZACION VISUAL DE TARJETAS DE AIRE Y PROYECTOR
    // -------------------------------------------------------------------------
    function actualizarVistaAire() {
        if (pastillaAire) {
            pastillaAire.className = `estado-pastilla ${estadoAire.encendido ? 'encendido' : 'apagado'}`;
            pastillaAire.textContent = estadoAire.encendido
                ? `ENCENDIDO · ${formatearTemperatura(estadoAire.temp)}`
                : 'APAGADO';
        }
        if (iconoAire) {
            iconoAire.classList.toggle('aire-encendido', estadoAire.encendido);
        }
    }

    function actualizarVistaProyector() {
        if (pastillaProyector) {
            pastillaProyector.className = `estado-pastilla ${estadoProyector.encendido ? 'encendido' : 'apagado'}`;
            pastillaProyector.textContent = estadoProyector.encendido
                ? `ENCENDIDO · ${estadoProyector.fuente.toUpperCase()}`
                : 'APAGADO';
        }

        if (iconoProyector) {
            iconoProyector.classList.toggle('proyector-encendido', estadoProyector.encendido);
        }

        if (etiquetaProyFuente) {
            etiquetaProyFuente.textContent = estadoProyector.fuente.toUpperCase();
        }

        document.querySelectorAll('[data-proy-fuente]').forEach(boton => {
            boton.classList.toggle('activo', boton.getAttribute('data-proy-fuente') === estadoProyector.fuente);
        });

        if (botonProyCongelar) {
            botonProyCongelar.classList.toggle('activo', estadoProyector.congelado);
            botonProyCongelar.innerHTML = estadoProyector.congelado
                ? '<svg class="icono-svg" viewBox="0 0 24 24" aria-hidden="true"><polygon points="5 3 19 12 5 21 5 3"></polygon></svg><span>Reanudar Imagen (Congelada)</span>'
                : '<svg class="icono-svg" viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="4" width="4" height="16"></rect><rect x="14" y="4" width="4" height="16"></rect></svg><span>Congelar Imagen</span>';
        }

        if (botonProySilenciarPantalla) {
            botonProySilenciarPantalla.classList.toggle('activo', estadoProyector.pantallaNegra);
            botonProySilenciarPantalla.innerHTML = estadoProyector.pantallaNegra
                ? '<svg class="icono-svg" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="9"></circle></svg><span>Mostrar Imagen (Oculta)</span>'
                : '<svg class="icono-svg" viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="3" width="18" height="18" rx="2"></rect></svg><span>Pantalla en Negro</span>';
        }

        const estaSilenciado = (estadoProyector.volumen === 0);
        if (textoVolumenProy) {
            textoVolumenProy.textContent = estaSilenciado ? 'SILENCIO' : `${estadoProyector.volumen}%`;
            textoVolumenProy.classList.toggle('silenciado', estaSilenciado);
        }

        if (deslizadorProyVol && document.activeElement !== deslizadorProyVol) {
            deslizadorProyVol.value = String(estadoProyector.volumen);
            deslizadorProyVol.classList.toggle('esta-silenciado', estaSilenciado);
        }

        if (botonProyVolSilencio) {
            botonProyVolSilencio.classList.toggle('activo', estaSilenciado);
            botonProyVolSilencio.title = estaSilenciado ? 'Restaurar audio (actualmente silenciado)' : 'Silenciar audio';
        }

        document.querySelectorAll('.boton-vol-nivel').forEach(nivel => {
            const valor = parseInt(nivel.dataset.vol, 10);
            nivel.classList.toggle('activo', !estaSilenciado && estadoProyector.volumen === valor);
        });
    }

    // -------------------------------------------------------------------------
    // 8. SINCRONIZACION PERIODICA DE ESTADO CON EL ESP32
    // -------------------------------------------------------------------------
    async function consultarEstado() {
        if (actualizacionEnCurso) return;
        actualizacionEnCurso = true;

        try {
            const respuesta = await fetch(`api/estado.php?aula_id=${aulaActualId}`, {
                headers: { 'Accept': 'application/json' }
            });

            if (!respuesta.ok) {
                if (respuesta.status === 401) {
                    window.location.href = 'login.php';
                    return;
                }
                throw new Error(`HTTP ${respuesta.status}`);
            }

            const datos = await respuesta.json();
            if (datos && datos.ok) {
                renderizarEstado(datos);
            }
        } catch (error) {
            console.error('Error al actualizar estado:', error);
            actualizarIndicadorConexion(false);
        } finally {
            actualizacionEnCurso = false;
        }
    }

    function iniciarTemporizadorConsulta() {
        if (temporizadorConsulta) clearInterval(temporizadorConsulta);
        const intervalo = preferenciasActuales?.intervaloSync || 3000;
        temporizadorConsulta = setInterval(consultarEstado, intervalo);
    }

    function actualizarIndicadorConexion(conectado) {
        if (!insigniaConexion || !textoConexion) return;
        if (conectado) {
            insigniaConexion.className = 'insignia-conexion en-linea';
            textoConexion.textContent = 'EN LINEA';
        } else {
            insigniaConexion.className = 'insignia-conexion sin-conexion';
            textoConexion.textContent = 'DESCONECTADO';
        }
    }

    function renderizarEstado(datos) {
        if (datos.aula_id) {
            aulaActualId = parseInt(datos.aula_id, 10);
            if (selectorAulaCabecera && String(selectorAulaCabecera.value) !== String(aulaActualId)) {
                selectorAulaCabecera.value = aulaActualId;
            }
        }

        actualizarIndicadorConexion(Boolean(datos.esp32_online));

        // Guardar la direccion IP del ESP32 localmente como referencia
        if (datos.ip && /^\d{1,3}(\.\d{1,3}){3}$/.test(datos.ip)) {
            try { localStorage.setItem('control_aula_esp32_ip', datos.ip); } catch (e) {}
        }

        // Etiqueta de modelo y protocolo del aire acondicionado
        if (datos.hardware) {
            const textoEquipoAire = document.getElementById('textoEquipoAire');
            if (textoEquipoAire) {
                textoEquipoAire.textContent = `${datos.hardware.marca_aire || 'Star Series'} · ${datos.hardware.protocolo_aire || 'Coolix'}`;
            }
        }

        // 1. Estado de iluminacion
        const lucesEncendidas = (datos.luces === 1 || datos.luces_reales === 1 || datos.luces_deseadas === 1);
        estadoLucesActual = lucesEncendidas;
        if (pastillaLuces) {
            pastillaLuces.className = `estado-pastilla ${lucesEncendidas ? 'encendido' : 'apagado'}`;
            pastillaLuces.textContent = lucesEncendidas ? 'ENCENDIDAS' : 'APAGADAS';
        }
        if (iconoLuces) {
            iconoLuces.classList.toggle('luces-encendidas', lucesEncendidas);
        }

        // 2. Estado de aire acondicionado
        estadoAire.encendido = Boolean(datos.aire_encendido);
        if (datos.aire_temp) estadoAire.temp = parseInt(datos.aire_temp, 10);
        if (datos.aire_modo) estadoAire.modo = datos.aire_modo;
        if (datos.aire_fan) estadoAire.ventilador = datos.aire_fan;
        if (datos.aire_swing !== undefined) estadoAire.oscilacion = Boolean(datos.aire_swing);
        actualizarVistaAire();

        // 3. Estado del proyector
        estadoProyector.encendido = Boolean(datos.proyector_encendido);
        if (datos.proyector_fuente) estadoProyector.fuente = datos.proyector_fuente;
        if (datos.proyector_freeze !== undefined) estadoProyector.congelado = Boolean(datos.proyector_freeze);
        if (datos.proyector_mute !== undefined) estadoProyector.pantallaNegra = Boolean(datos.proyector_mute);
        if (datos.proyector_volumen !== undefined) estadoProyector.volumen = parseInt(datos.proyector_volumen, 10);
        actualizarVistaProyector();

        // Aviso si existen comandos infrarrojos pendientes
        if (colaAireInfo && colaProyectorInfo) {
            if (datos.comandos_ir_pendientes > 0) {
                colaAireInfo.style.display = 'block';
                colaAireInfo.textContent = `(${datos.comandos_ir_pendientes} comando IR en cola para esta aula...)`;
                colaProyectorInfo.style.display = 'block';
                colaProyectorInfo.textContent = `(${datos.comandos_ir_pendientes} comando IR en cola para esta aula...)`;
            } else {
                colaAireInfo.style.display = 'none';
                colaProyectorInfo.style.display = 'none';
            }
        }
    }

    // -------------------------------------------------------------------------
    // 9. ENVIO DE ORDENES A LOS EQUIPOS DEL AULA (LUCES, AIRE, PROYECTOR, ESCENAS)
    // -------------------------------------------------------------------------
    async function cambiarLuces(estadoDeseado) {
        emitirTonoConfirmacion(estadoDeseado === 1 ? 880 : 620, 55);
        if (botonLucesEncender) botonLucesEncender.disabled = true;
        if (botonLucesApagar) botonLucesApagar.disabled = true;

        try {
            const respuesta = await fetch('api/luces.php', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'X-CSRF-Token': tokenCsrf
                },
                body: JSON.stringify({
                    aula_id: aulaActualId,
                    estado: estadoDeseado,
                    csrf_token: tokenCsrf
                })
            });

            const datos = await respuesta.json();
            if (datos.ok) {
                await consultarEstado();
                if (esAdmin) {
                    cargarRegistroEventos();
                    cargarAulas();
                }
            } else {
                alert(datos.error || 'No se pudo cambiar el estado de las luces');
            }
        } catch (err) {
            console.error('Error al cambiar luces:', err);
            alert('Error de conexión con el ESP32');
        } finally {
            if (botonLucesEncender) botonLucesEncender.disabled = false;
            if (botonLucesApagar) botonLucesApagar.disabled = false;
        }
    }

    async function enviarControlAire(opciones) {
        emitirTonoConfirmacion(opciones.accion === 'apagar' ? 580 : 840, 50);

        const datosEnvio = {
            aula_id: aulaActualId,
            accion: opciones.accion || 'ajustar',
            temp: opciones.temp !== undefined ? opciones.temp : estadoAire.temp,
            modo: opciones.modo !== undefined ? opciones.modo : estadoAire.modo,
            fan: opciones.fan !== undefined ? opciones.fan : estadoAire.ventilador,
            swing: opciones.swing !== undefined ? (opciones.swing ? 1 : 0) : (estadoAire.oscilacion ? 1 : 0),
            csrf_token: tokenCsrf
        };

        // Actualizacion inmediata en pantalla para respuesta fluida
        estadoAire.encendido = (datosEnvio.accion !== 'apagar');
        estadoAire.temp = datosEnvio.temp;
        estadoAire.modo = datosEnvio.modo;
        estadoAire.ventilador = datosEnvio.fan;
        estadoAire.oscilacion = Boolean(datosEnvio.swing);
        actualizarVistaAire();

        try {
            const respuesta = await fetch('api/aire.php', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'X-CSRF-Token': tokenCsrf
                },
                body: JSON.stringify(datosEnvio)
            });
            const datos = await respuesta.json();
            if (datos.ok) {
                estadoAire.encendido = Boolean(datos.aire_encendido);
                estadoAire.temp = parseInt(datos.aire_temp, 10);
                estadoAire.modo = datos.aire_modo;
                estadoAire.ventilador = datos.aire_fan;
                estadoAire.oscilacion = Boolean(datos.aire_swing);
                actualizarVistaAire();
                await consultarEstado();
                if (esAdmin) {
                    cargarRegistroEventos();
                    cargarAulas();
                }
            } else {
                alert(datos.error || 'Error al controlar el aire acondicionado');
            }
        } catch (err) {
            console.error('Error en api/aire.php:', err);
            alert('Error de conexión con el ESP32');
        }
    }

    async function enviarControlProyector(accion, extra = {}) {
        if (accion === 'apagar' && preferenciasActuales.confirmarApagado) {
            if (!confirm('¿Confirmás que querés apagar el proyector del aula?')) {
                return;
            }
        }

        if (accion === 'apagar' && colaProyectorInfo) {
            colaProyectorInfo.style.display = 'block';
            colaProyectorInfo.textContent = 'Enviando doble pulso de apagado Epson (2 seg)...';
            setTimeout(() => {
                if (colaProyectorInfo && colaProyectorInfo.textContent === 'Enviando doble pulso de apagado Epson (2 seg)...') {
                    colaProyectorInfo.style.display = 'none';
                    colaProyectorInfo.textContent = '';
                }
            }, 4000);
        }

        emitirTonoConfirmacion(accion === 'apagar' ? 560 : 800, 55);

        try {
            const respuesta = await fetch('api/proyector.php', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'X-CSRF-Token': tokenCsrf
                },
                body: JSON.stringify({
                    aula_id: aulaActualId,
                    accion: accion,
                    ...extra,
                    csrf_token: tokenCsrf
                })
            });
            const datos = await respuesta.json();
            if (datos.ok) {
                estadoProyector.encendido = Boolean(datos.proyector_encendido);
                estadoProyector.fuente = datos.proyector_fuente || estadoProyector.fuente;
                estadoProyector.congelado = Boolean(datos.proyector_freeze);
                estadoProyector.pantallaNegra = Boolean(datos.proyector_mute);
                estadoProyector.volumen = parseInt(datos.proyector_volumen, 10);
                actualizarVistaProyector();
                await consultarEstado();
                if (esAdmin) {
                    cargarRegistroEventos();
                    cargarAulas();
                }
            } else {
                alert(datos.error || 'Error al controlar el proyector');
            }
        } catch (err) {
            console.error('Error en api/proyector.php:', err);
            alert('Error de conexión con el ESP32');
        }
    }

    async function ejecutarEscenaAula(escena) {
        if (escena === 'cerrar_aula' && preferenciasActuales.confirmarApagado) {
            if (!confirm('¿Querés ejecutar "Cerrar Aula"? Se apagarán las luces, el aire acondicionado y el proyector.')) {
                return;
            }
        }

        emitirTonoConfirmacion(920, 75);

        try {
            const respuesta = await fetch('api/escenas.php', {
                method: 'POST',
                headers: {
                    'Content-Type': 'application/json',
                    'X-CSRF-Token': tokenCsrf
                },
                body: JSON.stringify({
                    aula_id: aulaActualId,
                    escena: escena,
                    aire_temp: preferenciasActuales.prefAireTemp,
                    aire_modo: preferenciasActuales.prefAireModo,
                    pref_aire_temp: preferenciasActuales.prefAireTemp,
                    pref_aire_modo: preferenciasActuales.prefAireModo,
                    csrf_token: tokenCsrf
                })
            });
            const datos = await respuesta.json();
            if (datos.ok) {
                if (avisoEscenas) {
                    avisoEscenas.textContent = datos.mensaje;
                    avisoEscenas.style.display = 'inline-block';
                    setTimeout(() => {
                        if (avisoEscenas) {
                            avisoEscenas.textContent = '';
                            avisoEscenas.style.display = 'none';
                        }
                    }, 4000);
                }
                await consultarEstado();
                if (esAdmin) {
                    cargarRegistroEventos();
                    cargarAulas();
                }
            } else {
                alert(datos.error || 'No se pudo ejecutar la escena');
            }
        } catch (err) {
            console.error('Error en api/escenas.php:', err);
            alert('Error de conexión con el ESP32');
        }
    }

    // -------------------------------------------------------------------------
    // 10. GESTION MULTI-AULA, TIPOS DE ESPACIO Y TABLERO EN TIEMPO REAL
    // -------------------------------------------------------------------------
    let listaTiposEspacio = [
        { id: 1, nombre: 'Aula', icono: 'ico-puerta' },
        { id: 2, nombre: 'Laboratorio', icono: 'ico-procesador' },
        { id: 3, nombre: 'Taller', icono: 'ico-herramientas' },
        { id: 4, nombre: 'SUM', icono: 'ico-personas' },
        { id: 5, nombre: 'Biblioteca', icono: 'ico-libro' },
        { id: 6, nombre: 'Otro', icono: 'ico-edificio' }
    ];
    let filtroEstadoTablero = 'todos';

    // Convierte posibles nombres de iconos heredados a los nombres en espanol
    function normalizarClaseIcono(nombreIcono) {
        const mapa = {
            'bi-door-open': 'ico-puerta',
            'bi-cpu': 'ico-procesador',
            'bi-tools': 'ico-herramientas',
            'bi-people': 'ico-personas',
            'bi-book': 'ico-libro',
            'bi-building': 'ico-edificio',
            'bi-briefcase': 'ico-maletin',
            'bi-pc-display': 'ico-computadora',
            'bi-easel2': 'ico-pizarra',
            'bi-mortarboard': 'ico-academico',
            'bi-house-door': 'ico-casa'
        };
        if (!nombreIcono) return 'ico-edificio';
        return mapa[nombreIcono] || nombreIcono;
    }

    function obtenerIconoTipo(tipoNombre) {
        const encontrado = listaTiposEspacio.find(
            t => String(t.nombre).toLowerCase() === String(tipoNombre || 'Aula').toLowerCase()
        );
        if (encontrado && encontrado.icono) return normalizarClaseIcono(encontrado.icono);
        if (tipoNombre === 'Laboratorio') return 'ico-procesador';
        if (tipoNombre === 'Taller') return 'ico-herramientas';
        return 'ico-puerta';
    }

    function actualizarResumenInstitucional(aulas) {
        const elEnLinea = document.getElementById('resumenEnLinea');
        const elLuces = document.getElementById('resumenLuces');
        const elAires = document.getElementById('resumenAires');
        const elProyectores = document.getElementById('resumenProyectores');
        if (!elEnLinea) return;

        const total = aulas.length;
        let enLinea = 0;
        let luces = 0;
        let aires = 0;
        let proyectores = 0;

        aulas.forEach(a => {
            if (a.online) enLinea++;
            const est = a.estado || {};
            if (est.luces === 1) luces++;
            if (est.aire_encendido === 1) aires++;
            if (est.proyector_encendido === 1) proyectores++;
        });

        elEnLinea.textContent = `${enLinea} / ${total}`;
        if (elLuces) elLuces.textContent = String(luces);
        if (elAires) elAires.textContent = String(aires);
        if (elProyectores) elProyectores.textContent = String(proyectores);
    }

    async function cargarAulas() {
        try {
            const respuesta = await fetch('api/aulas.php');
            if (!respuesta.ok) {
                if (respuesta.status === 401) { window.location.href = 'login.php'; return; }
                return;
            }
            const datos = await respuesta.json();
            if (datos.ok && Array.isArray(datos.aulas)) {
                listaAulas = datos.aulas;

                // Actualizar selector de cabecera (solo visible para admin)
                if (selectorAulaCabecera) {
                    const idPrevio = selectorAulaCabecera.value ? parseInt(selectorAulaCabecera.value, 10) : aulaActualId;
                    selectorAulaCabecera.innerHTML = '';
                    listaAulas.forEach(aula => {
                        const opcion = document.createElement('option');
                        opcion.value = aula.id;
                        opcion.textContent = limpiarNombreAula(aula.nombre);
                        selectorAulaCabecera.appendChild(opcion);
                    });

                    const existe = listaAulas.some(a => a.id === idPrevio);
                    aulaActualId = existe ? idPrevio : (listaAulas[0] ? listaAulas[0].id : 1);
                    selectorAulaCabecera.value = aulaActualId;
                    localStorage.setItem('control_aula_activa_id', aulaActualId);
                } else {
                    if (window.AULA_SESION_ID) {
                        aulaActualId = parseInt(window.AULA_SESION_ID, 10);
                    } else if (listaAulas[0]) {
                        aulaActualId = listaAulas[0].id;
                    }
                }

                // Actualizar selector de filtro en la pestana Registro de Eventos
                const filtroRegistroAula = document.getElementById('filtroRegistroAula');
                if (filtroRegistroAula) {
                    const seleccionPrevia = filtroRegistroAula.value;
                    filtroRegistroAula.innerHTML = '<option value="">Todos los espacios</option>';
                    listaAulas.forEach(aula => {
                        const opcion = document.createElement('option');
                        opcion.value = aula.id;
                        opcion.textContent = aula.nombre;
                        filtroRegistroAula.appendChild(opcion);
                    });
                    if (seleccionPrevia) filtroRegistroAula.value = seleccionPrevia;
                }

                if (esAdmin) {
                    renderizarTableroAulas(listaAulas);
                    renderizarTablaAulas(listaAulas);
                }
            }
        } catch (e) {
            console.error('Error al cargar aulas:', e);
        }
    }

    async function cargarTiposEspacio() {
        if (!esAdmin) return;
        try {
            const respuesta = await fetch('api/tipos_espacio.php');
            const datos = await respuesta.json();
            if (datos.ok && Array.isArray(datos.tipos)) {
                listaTiposEspacio = datos.tipos;
                renderizarTiposEspacio();
            }
        } catch (e) {
            console.error('Error al cargar tipos de espacio:', e);
        }
    }

    function renderizarTiposEspacio() {
        const contEtiquetas = document.getElementById('listaTiposEspacio');
        const selTipoForm = document.getElementById('aulaTipo');
        const selTipoFiltro = document.getElementById('filtroTableroTipo');

        if (contEtiquetas) {
            contEtiquetas.innerHTML = '';
            listaTiposEspacio.forEach(tipo => {
                const etiqueta = document.createElement('span');
                etiqueta.className = 'etiqueta-tipo';
                const esBase = String(tipo.nombre).toLowerCase() === 'aula';
                const claseIcono = normalizarClaseIcono(tipo.icono || 'ico-edificio');
                etiqueta.innerHTML = `
                    <i class="icono ${escaparHtml(claseIcono)} texto-primario"></i>
                    <span>${escaparHtml(tipo.nombre)}</span>
                    ${!esBase ? `<button type="button" class="etiqueta-tipo-borrar" data-id="${tipo.id}" data-nombre="${escaparHtml(tipo.nombre)}" title="Eliminar tipo">&times;</button>` : ''}
                `;
                contEtiquetas.appendChild(etiqueta);
            });

            contEtiquetas.querySelectorAll('.etiqueta-tipo-borrar').forEach(boton => {
                boton.addEventListener('click', async () => {
                    const id = parseInt(boton.dataset.id, 10);
                    const nombre = boton.dataset.nombre;
                    if (!confirm(`¿Eliminar el tipo de espacio '${nombre}'?`)) return;
                    const aviso = document.getElementById('avisoTiposEspacio');
                    try {
                        const respuesta = await fetch('api/tipos_espacio.php', {
                            method: 'POST',
                            headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                            body: JSON.stringify({ operacion: 'eliminar', id, csrf_token: tokenCsrf })
                        });
                        const datos = await respuesta.json();
                        if (datos.ok) {
                            if (aviso) {
                                aviso.className = 'alerta alerta-exito';
                                aviso.textContent = datos.mensaje;
                                setTimeout(() => { aviso.textContent = ''; aviso.className = ''; }, 3500);
                            }
                            cargarTiposEspacio();
                        } else if (aviso) {
                            aviso.className = 'alerta alerta-error';
                            aviso.textContent = datos.error || 'No se pudo eliminar el tipo';
                        }
                    } catch (err) {
                        alert('Error de conexión con el ESP32');
                    }
                });
            });
        }

        if (selTipoForm) {
            const valorPrevio = selTipoForm.value || 'Aula';
            selTipoForm.innerHTML = '';
            listaTiposEspacio.forEach(tipo => {
                const opcion = document.createElement('option');
                opcion.value = tipo.nombre;
                opcion.textContent = tipo.nombre;
                selTipoForm.appendChild(opcion);
            });
            if (Array.from(selTipoForm.options).some(o => o.value === valorPrevio)) {
                selTipoForm.value = valorPrevio;
            }
        }

        if (selTipoFiltro) {
            const valorPrevioFiltro = selTipoFiltro.value || '';
            selTipoFiltro.innerHTML = '<option value="">Todos los tipos</option>';
            listaTiposEspacio.forEach(tipo => {
                const opcion = document.createElement('option');
                opcion.value = tipo.nombre;
                opcion.textContent = tipo.nombre;
                selTipoFiltro.appendChild(opcion);
            });
            selTipoFiltro.value = valorPrevioFiltro;
        }
    }

    function renderizarTableroAulas(aulas) {
        if (!grillaTableroAulas) return;
        actualizarResumenInstitucional(aulas || []);
        grillaTableroAulas.innerHTML = '';

        if (!aulas || aulas.length === 0) {
            grillaTableroAulas.innerHTML = '<div style="grid-column:1/-1; text-align:center; padding:20px; color:var(--texto-secundario);">No hay aulas registradas en el sistema</div>';
            return;
        }

        const consultaTexto = (document.getElementById('filtroTableroTexto')?.value || '').trim().toLowerCase();
        const consultaTipo = document.getElementById('filtroTableroTipo')?.value || '';

        const filtradas = aulas.filter(aula => {
            if (consultaTexto && !String(aula.nombre || '').toLowerCase().includes(consultaTexto) && !String(aula.tipo || '').toLowerCase().includes(consultaTexto)) {
                return false;
            }
            if (consultaTipo && String(aula.tipo || '') !== consultaTipo) {
                return false;
            }
            if (filtroEstadoTablero === 'en-linea' && !aula.online) {
                return false;
            }
            if (filtroEstadoTablero === 'encendidos') {
                const est = aula.estado || {};
                if (!(est.luces === 1 || est.aire_encendido === 1 || est.proyector_encendido === 1)) {
                    return false;
                }
            }
            return true;
        });

        if (filtradas.length === 0) {
            grillaTableroAulas.innerHTML = '<div style="grid-column:1/-1; text-align:center; padding:20px; color:var(--texto-secundario);">No hay espacios que coincidan con el filtro aplicado.</div>';
            return;
        }

        filtradas.forEach(aula => {
            const tarjeta = document.createElement('div');
            const esAulaActiva = (aula.id === aulaActualId);
            const insigniaEstadoRed = aula.online
                ? '<span class="insignia insignia-exito">EN LINEA</span>'
                : '<span class="insignia insignia-peligro">DESCONECTADO</span>';

            tarjeta.className = `tarjeta sombra-chica relleno-3 caja-flex flex-columna separacion-2 ${esAulaActiva ? 'borde-primario borde-2' : ''}`;

            const est = aula.estado || {};
            const insigniaLuces = est.luces === 1
                ? '<span class="insignia insignia-advertencia">Luces ON</span>'
                : '<span class="insignia insignia-secundaria">Luces OFF</span>';

            const insigniaAire = est.aire_encendido === 1
                ? `<span class="insignia insignia-info">Aire ON · ${formatearTemperatura(est.aire_temp)} (${(est.aire_modo || 'frio').toUpperCase()})</span>`
                : '<span class="insignia insignia-secundaria">Aire OFF</span>';

            const insigniaProy = est.proyector_encendido === 1
                ? `<span class="insignia insignia-primaria">Proyector ON · ${(est.proyector_fuente || 'hdmi1').toUpperCase()}</span>`
                : '<span class="insignia insignia-secundaria">Proyector OFF</span>';

            const iconoTipo = obtenerIconoTipo(aula.tipo || 'Aula');
            const etiquetaTipo = `<span class="insignia insignia-secundaria"><i class="icono ${escaparHtml(iconoTipo)} margen-der-1"></i>${escaparHtml(aula.tipo || 'Aula')}</span>`;

            tarjeta.innerHTML = `
                <div class="caja-flex justificar-extremos alinear-inicio">
                    <div>
                        <h4 class="titulo-6 peso-negrita margen-abajo-1 caja-flex alinear-centro separacion-1 flex-envolver">
                            ${escaparHtml(aula.nombre)}
                            ${etiquetaTipo}
                            ${esAulaActiva ? '<span class="insignia insignia-primaria">ACTUAL</span>' : ''}
                        </h4>
                    </div>
                    ${insigniaEstadoRed}
                </div>

                <div class="caja-flex flex-envolver separacion-1 margen-vert-1">
                    ${insigniaLuces}
                    ${insigniaAire}
                    ${insigniaProy}
                </div>

                <div class="caja-flex separacion-2 margen-arriba-auto relleno-arriba-1">
                    <button type="button" class="boton boton-borde-primario boton-chico boton-tablero-operar flex-crecer" data-id="${aula.id}">
                        <i class="icono ico-controles"></i>
                        <span>Operar Aula</span>
                    </button>
                    <button type="button" class="boton boton-borde-peligro boton-chico boton-tablero-apagar" data-id="${aula.id}" data-nombre="${escaparHtml(aula.nombre)}" title="Apagar todo en esta aula">
                        <i class="icono ico-encendido"></i>
                        <span>Apagar Todo</span>
                    </button>
                </div>
            `;

            grillaTableroAulas.appendChild(tarjeta);
        });

        grillaTableroAulas.querySelectorAll('.boton-tablero-operar').forEach(boton => {
            boton.addEventListener('click', () => {
                const id = parseInt(boton.dataset.id, 10);
                if (selectorAulaCabecera) selectorAulaCabecera.value = id;
                aulaActualId = id;
                localStorage.setItem('control_aula_activa_id', id);
                consultarEstado();
                cargarAulas();
                window.scrollTo({ top: 0, behavior: 'smooth' });
            });
        });

        grillaTableroAulas.querySelectorAll('.boton-tablero-apagar').forEach(boton => {
            boton.addEventListener('click', async () => {
                const id = parseInt(boton.dataset.id, 10);
                const nombre = boton.dataset.nombre;
                if (!confirm(`¿Confirmás el apagado total de equipos (luces, aire y proyector) en '${nombre}'?`)) {
                    return;
                }
                boton.disabled = true;
                await apagarTodoEnAula(id);
                boton.disabled = false;
            });
        });
    }

    function renderizarTablaAulas(aulas) {
        if (!cuerpoTablaAulas) return;
        cuerpoTablaAulas.innerHTML = '';

        if (!aulas || aulas.length === 0) {
            cuerpoTablaAulas.innerHTML = '<tr><td colspan="5" class="texto-centro texto-secundario">No hay espacios registrados</td></tr>';
            return;
        }

        aulas.forEach(aula => {
            const fila = document.createElement('tr');
            const esActiva = Number(aula.activa) === 1;
            const activaTexto = esActiva ? 'Activa' : 'Inactiva';
            const claseBotonEstado = esActiva ? 'boton-borde-exito peso-semi' : 'boton-borde-secundario';
            const iconoEstado = esActiva ? 'ico-tilde-llena' : 'ico-pausa';
            const tipoNombre = aula.tipo || 'Aula';
            const iconoTipo = obtenerIconoTipo(tipoNombre);

            fila.innerHTML = `
                <td>
                    <div class="caja-flex alinear-centro separacion-2">
                        <span class="espacio-tabla-icono"><i class="icono ${iconoTipo}"></i></span>
                        <span class="peso-semi">${escaparHtml(aula.nombre)}</span>
                    </div>
                </td>
                <td><span class="insignia redondeado-pildora insignia-secundaria relleno-x-2 relleno-y-1">${escaparHtml(tipoNombre)}</span></td>
                <td>
                    <span class="etiqueta-codigo linea-flex alinear-centro separacion-1 relleno-x-2 relleno-y-1">
                        <i class="icono ico-persona texto-secundario"></i>
                        <span>${escaparHtml(aula.nombre)}</span>
                    </span>
                </td>
                <td>
                    <button type="button" class="boton boton-chico ${claseBotonEstado} boton-alternar-aula relleno-x-2 relleno-y-1" data-id="${aula.id}" title="Habilitar o deshabilitar temporalmente este espacio">
                        <i class="icono ${iconoEstado}"></i>
                        <span>${activaTexto}</span>
                    </button>
                </td>
                <td class="texto-derecha" style="white-space:nowrap;">
                    <div class="linea-flex alinear-centro separacion-2">
                        <button type="button" class="boton boton-borde-primario boton-chico relleno-x-2 relleno-y-1 boton-editar-aula"
                            data-id="${aula.id}"
                            data-nombre="${escaparHtml(aula.nombre)}"
                            data-tipo="${escaparHtml(tipoNombre)}">
                            <i class="icono ico-lapiz"></i>
                            <span>Editar</span>
                        </button>
                        ${aula.id > 1 ? `<button type="button" class="boton boton-borde-peligro boton-chico relleno-x-2 relleno-y-1 boton-eliminar-aula" data-id="${aula.id}" data-nombre="${escaparHtml(aula.nombre)}" title="Eliminar espacio"><i class="icono ico-basura"></i><span>Eliminar</span></button>` : ''}
                    </div>
                </td>
            `;

            cuerpoTablaAulas.appendChild(fila);
        });

        cuerpoTablaAulas.querySelectorAll('.boton-alternar-aula').forEach(boton => {
            boton.addEventListener('click', async () => {
                const id = parseInt(boton.dataset.id, 10);
                boton.disabled = true;
                try {
                    const respuesta = await fetch('api/aulas.php', {
                        method: 'POST',
                        headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                        body: JSON.stringify({ operacion: 'toggle_activa', id: id, csrf_token: tokenCsrf })
                    });
                    const datos = await respuesta.json();
                    if (datos.ok) {
                        cargarAulas();
                    } else {
                        alert(datos.error || 'No se pudo cambiar el estado del aula');
                    }
                } catch (e) {
                    alert('Error de conexión con el ESP32');
                } finally {
                    boton.disabled = false;
                }
            });
        });

        cuerpoTablaAulas.querySelectorAll('.boton-editar-aula').forEach(boton => {
            boton.addEventListener('click', () => {
                campoAulaId.value = boton.dataset.id;
                aulaNombre.value = boton.dataset.nombre;
                if (aulaTipo) aulaTipo.value = boton.dataset.tipo || 'Aula';
                if (aulaClave) {
                    aulaClave.value = '';
                    aulaClave.placeholder = 'Dejar vacío para no modificarla';
                }
                if (etiquetaAulaClave) etiquetaAulaClave.textContent = 'Nueva Contraseña (opcional)';
                tituloFormularioAula.textContent = `Editar espacio: ${boton.dataset.nombre}`;
                textoBotonGuardarAula.textContent = 'Actualizar Espacio';
                formularioAula.scrollIntoView({ behavior: 'smooth' });
            });
        });

        cuerpoTablaAulas.querySelectorAll('.boton-eliminar-aula').forEach(boton => {
            boton.addEventListener('click', async () => {
                const id = parseInt(boton.dataset.id, 10);
                const nombre = boton.dataset.nombre;
                if (!confirm(`¿Eliminar definitivamente el espacio '${nombre}'?`)) {
                    return;
                }
                boton.disabled = true;
                try {
                    const respuesta = await fetch('api/aulas.php', {
                        method: 'POST',
                        headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                        body: JSON.stringify({ operacion: 'eliminar', id: id, csrf_token: tokenCsrf })
                    });
                    const datos = await respuesta.json();
                    if (datos.ok) {
                        alert(datos.mensaje);
                        if (aulaActualId === id) {
                            aulaActualId = 1;
                            localStorage.setItem('control_aula_activa_id', 1);
                        }
                        cargarAulas();
                        consultarEstado();
                    } else {
                        alert(datos.error || 'Error al eliminar aula');
                    }
                } catch (e) {
                    alert('Error de conexión con el ESP32');
                } finally {
                    boton.disabled = false;
                }
            });
        });
    }

    async function apagarTodoEnAula(aulaId) {
        emitirTonoConfirmacion(520, 90);
        try {
            const respuesta = await fetch('api/aulas.php', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                body: JSON.stringify({ operacion: 'apagar_todo', aula_id: aulaId, csrf_token: tokenCsrf })
            });
            const datos = await respuesta.json();
            if (datos.ok) {
                if (avisoTableroAulas) {
                    avisoTableroAulas.className = 'alerta alerta-exito';
                    avisoTableroAulas.textContent = datos.mensaje;
                    setTimeout(() => { avisoTableroAulas.textContent = ''; avisoTableroAulas.className = ''; }, 4000);
                }
                await cargarAulas();
                await consultarEstado();
                if (esAdmin) cargarRegistroEventos();
            } else {
                alert(datos.error || 'Error al apagar el aula');
            }
        } catch (e) {
            alert('Error de conexión con el ESP32');
        }
    }

    function limpiarFormularioAula() {
        if (!formularioAula) return;
        formularioAula.reset();
        if (campoAulaId) campoAulaId.value = '0';
        if (aulaTipo) aulaTipo.value = 'Aula';
        if (aulaClave) {
            aulaClave.value = '';
            aulaClave.placeholder = 'Dejar en blanco para mantener o usar aula123';
        }
        if (etiquetaAulaClave) etiquetaAulaClave.textContent = 'Contraseña de Acceso';
        if (tituloFormularioAula) tituloFormularioAula.textContent = 'Dar de alta nuevo espacio físico';
        if (textoBotonGuardarAula) textoBotonGuardarAula.textContent = 'Guardar Espacio';
        if (avisoFormularioAula) {
            avisoFormularioAula.textContent = '';
            avisoFormularioAula.className = '';
        }
    }

    // -------------------------------------------------------------------------
    // 11. GESTION DE ADMINISTRADORES (EXCLUSIVO ADMIN)
    // -------------------------------------------------------------------------
    function limpiarFormularioUsuario() {
        if (!formularioUsuario) return;
        formularioUsuario.reset();
        const elId = document.getElementById('usrId');
        if (elId) elId.value = '0';
        const elRol = document.getElementById('usrRol');
        if (elRol) elRol.value = 'admin';
        if (tituloFormularioUsuario) tituloFormularioUsuario.textContent = 'Dar de alta nuevo administrador';
        if (textoBotonGuardarUsuario) textoBotonGuardarUsuario.textContent = 'Crear Administrador';
        if (etiquetaUsrClave) etiquetaUsrClave.textContent = 'Contraseña (obligatoria)';
        const campoClave = document.getElementById('usrClave');
        if (campoClave) {
            campoClave.required = true;
            campoClave.placeholder = 'Mínimo 4 caracteres';
        }
    }

    async function cargarUsuarios() {
        if (!esAdmin || !cuerpoTablaUsuarios) return;

        try {
            const respuesta = await fetch('api/usuarios.php');
            const datos = await respuesta.json();

            if (datos.ok && Array.isArray(datos.usuarios)) {
                const administradores = datos.usuarios.filter(u => u.rol === 'admin');
                cuerpoTablaUsuarios.innerHTML = '';
                if (administradores.length === 0) {
                    cuerpoTablaUsuarios.innerHTML = '<tr><td colspan="4" class="texto-centro relleno-y-3 texto-secundario">Sin cuentas administrativas registradas</td></tr>';
                    return;
                }
                administradores.forEach(usr => {
                    const fila = document.createElement('tr');
                    const esMiUsuario = (usr.id === idUsuarioActual);
                    const insigniaEstado = usr.activo === 1
                        ? '<span class="insignia insignia-exito relleno-x-2 relleno-y-1"><i class="icono ico-tilde-llena margen-der-1"></i>Activo</span>'
                        : '<span class="insignia insignia-secundaria relleno-x-2 relleno-y-1"><i class="icono ico-pausa margen-der-1"></i>Inactivo</span>';

                    let botonesAccion = `
                        <button type="button" class="boton boton-borde-primario boton-chico relleno-x-2 relleno-y-1 boton-editar-usuario"
                            data-id="${usr.id}"
                            data-usuario="${escaparHtml(usr.usuario)}"
                            data-nombre="${escaparHtml(usr.nombre_completo)}"
                            data-rol="admin"
                            data-activo="${usr.activo}">
                            <i class="icono ico-lapiz"></i> Editar
                        </button>
                    `;

                    if (!esMiUsuario) {
                        botonesAccion += `
                            <button type="button" class="boton boton-borde-secundario boton-chico relleno-x-2 relleno-y-1 boton-alternar-usuario"
                                data-id="${usr.id}"
                                data-usuario="${escaparHtml(usr.usuario)}"
                                title="${usr.activo === 1 ? 'Desactivar acceso' : 'Reactivar acceso'}">
                                ${usr.activo === 1 ? 'Desactivar' : 'Activar'}
                            </button>
                            <button type="button" class="boton boton-borde-peligro boton-chico relleno-x-2 relleno-y-1 boton-eliminar-usuario"
                                data-id="${usr.id}"
                                data-usuario="${escaparHtml(usr.usuario)}">
                                <i class="icono ico-basura"></i> Eliminar
                            </button>
                        `;
                    } else {
                        botonesAccion += ' <span class="insignia insignia-clara borde texto-secundario">Sesión actual</span>';
                    }

                    fila.innerHTML = `
                        <td>
                            <span class="etiqueta-codigo linea-flex alinear-centro separacion-1 relleno-x-2 relleno-y-1">
                                <i class="icono ico-escudo-candado texto-primario"></i>
                                <strong>${escaparHtml(usr.usuario)}</strong>
                            </span>
                        </td>
                        <td class="peso-medio">${escaparHtml(usr.nombre_completo)}</td>
                        <td>${insigniaEstado}</td>
                        <td class="texto-derecha" style="white-space:nowrap;">
                            <div class="linea-flex alinear-centro separacion-2">${botonesAccion}</div>
                        </td>
                    `;
                    cuerpoTablaUsuarios.appendChild(fila);
                });

                document.querySelectorAll('.boton-editar-usuario').forEach(boton => {
                    boton.addEventListener('click', () => {
                        document.getElementById('usrId').value = boton.dataset.id;
                        document.getElementById('usrUsuario').value = boton.dataset.usuario;
                        document.getElementById('usrNombre').value = boton.dataset.nombre;
                        document.getElementById('usrRol').value = boton.dataset.rol;
                        const campoClave = document.getElementById('usrClave');
                        if (campoClave) {
                            campoClave.value = '';
                            campoClave.required = false;
                            campoClave.placeholder = 'Dejar en blanco para mantener la actual';
                        }
                        if (tituloFormularioUsuario) tituloFormularioUsuario.textContent = `Editando usuario: ${boton.dataset.usuario}`;
                        if (textoBotonGuardarUsuario) textoBotonGuardarUsuario.textContent = 'Guardar Cambios';
                        if (etiquetaUsrClave) etiquetaUsrClave.textContent = 'Nueva Contraseña (opcional)';
                        document.getElementById('usrUsuario').scrollIntoView({ behavior: 'smooth' });
                    });
                });

                document.querySelectorAll('.boton-alternar-usuario').forEach(boton => {
                    boton.addEventListener('click', async () => {
                        try {
                            const respuesta = await fetch('api/usuarios.php', {
                                method: 'POST',
                                headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                                body: JSON.stringify({
                                    operacion: 'toggle_activo',
                                    id: parseInt(boton.dataset.id, 10),
                                    csrf_token: tokenCsrf
                                })
                            });
                            const datosResp = await respuesta.json();
                            if (datosResp.ok) {
                                cargarUsuarios();
                                cargarRegistroEventos();
                            } else {
                                alert(datosResp.error || 'No se pudo cambiar el estado del usuario');
                            }
                        } catch (err) {
                            alert('Error de conexión con el ESP32');
                        }
                    });
                });

                document.querySelectorAll('.boton-eliminar-usuario').forEach(boton => {
                    boton.addEventListener('click', async () => {
                        const nombreUsr = boton.dataset.usuario;
                        if (!confirm(`¿Está seguro de que desea eliminar al usuario "${nombreUsr}"?`)) {
                            return;
                        }
                        try {
                            const respuesta = await fetch('api/usuarios.php', {
                                method: 'POST',
                                headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                                body: JSON.stringify({
                                    operacion: 'eliminar',
                                    id: parseInt(boton.dataset.id, 10),
                                    csrf_token: tokenCsrf
                                })
                            });
                            const datosResp = await respuesta.json();
                            if (datosResp.ok) {
                                if (avisoFormularioUsuario) {
                                    avisoFormularioUsuario.className = 'alerta alerta-exito';
                                    avisoFormularioUsuario.textContent = datosResp.mensaje;
                                }
                                cargarUsuarios();
                                cargarRegistroEventos();
                            } else {
                                alert(datosResp.error || 'No se pudo eliminar el usuario');
                            }
                        } catch (err) {
                            alert('Error de conexión con el ESP32');
                        }
                    });
                });
            }
        } catch (e) {
            console.error('Error al cargar usuarios:', e);
        }
    }

    if (botonLimpiarFormularioUsuario) {
        botonLimpiarFormularioUsuario.addEventListener('click', () => {
            limpiarFormularioUsuario();
            if (avisoFormularioUsuario) {
                avisoFormularioUsuario.textContent = '';
                avisoFormularioUsuario.className = '';
            }
        });
    }

    if (formularioUsuario) {
        formularioUsuario.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            if (avisoFormularioUsuario) {
                avisoFormularioUsuario.textContent = '';
                avisoFormularioUsuario.className = '';
            }

            const id = parseInt(document.getElementById('usrId').value || '0', 10);
            const rol = document.getElementById('usrRol').value;

            const datosEnvio = {
                operacion: id > 0 ? 'editar' : 'crear',
                id: id,
                usuario: document.getElementById('usrUsuario').value.trim(),
                nombre_completo: document.getElementById('usrNombre').value.trim(),
                rol: rol,
                password: document.getElementById('usrClave').value,
                activo: 1,
                aulas_permitidas: 'todas',
                csrf_token: tokenCsrf
            };

            try {
                const respuesta = await fetch('api/usuarios.php', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                    body: JSON.stringify(datosEnvio)
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    if (avisoFormularioUsuario) {
                        avisoFormularioUsuario.className = 'alerta alerta-exito';
                        avisoFormularioUsuario.textContent = datos.mensaje || 'Usuario guardado exitosamente';
                    }
                    limpiarFormularioUsuario();
                    cargarUsuarios();
                    cargarRegistroEventos();
                } else if (avisoFormularioUsuario) {
                    avisoFormularioUsuario.className = 'alerta alerta-error';
                    avisoFormularioUsuario.textContent = datos.error || 'Error al guardar el usuario';
                }
            } catch (err) {
                if (avisoFormularioUsuario) {
                    avisoFormularioUsuario.className = 'alerta alerta-error';
                    avisoFormularioUsuario.textContent = 'Error de conexión con el ESP32';
                }
            }
        });
    }

    // -------------------------------------------------------------------------
    // 12. HORARIOS DE CIERRE AUTOMATICO (AHORRO ENERGETICO - ADMIN)
    // -------------------------------------------------------------------------
    async function cargarHorarios() {
        const cuerpo = document.getElementById('cuerpoTablaHorarios');
        const insigniaHora = document.getElementById('insigniaHoraServidor');
        if (!esAdmin || !cuerpo) return;

        try {
            const respuesta = await fetch('api/horarios.php');
            const datos = await respuesta.json();
            if (datos.ok) {
                if (insigniaHora && datos.hora_servidor) {
                    insigniaHora.innerHTML = `<i class="icono ico-reloj margen-der-1"></i>Hora equipo: ${escaparHtml(datos.hora_servidor)}`;
                }
                const reglas = datos.horarios || [];
                cuerpo.innerHTML = '';
                if (reglas.length === 0) {
                    cuerpo.innerHTML = '<tr><td colspan="6" class="texto-centro relleno-y-4 texto-secundario">Todavía no hay horarios programados. Agregá uno abajo (ej. Cierre Turno Tarde a las 18:30).</td></tr>';
                    return;
                }

                const mapaDias = {
                    '1,2,3,4,5': 'Lunes a Viernes',
                    '1,2,3,4,5,6': 'Lunes a Sábado',
                    '1,2,3,4,5,6,7': 'Todos los días'
                };
                const mapaAccion = {
                    'todo': 'Apagar Todo',
                    'luces': 'Solo Luces',
                    'aire': 'Solo Aires',
                    'proyector': 'Solo Proyectores'
                };

                reglas.forEach(regla => {
                    const fila = document.createElement('tr');
                    const activo = Number(regla.activo) === 1;
                    fila.innerHTML = `
                        <td class="peso-semi">${escaparHtml(regla.nombre)}</td>
                        <td><span class="etiqueta-codigo peso-negrita"><i class="icono ico-reloj margen-der-1 texto-primario"></i>${escaparHtml(regla.hora)} hs</span></td>
                        <td>${escaparHtml(mapaDias[regla.dias] || regla.dias)}</td>
                        <td><span class="insignia insignia-secundaria">${escaparHtml(mapaAccion[regla.accion] || regla.accion)}</span></td>
                        <td>
                            <button type="button" class="boton boton-chico ${activo ? 'boton-borde-exito peso-semi' : 'boton-borde-secundario'} boton-alternar-horario relleno-x-2 relleno-y-1" data-id="${regla.id}">
                                <i class="icono ${activo ? 'ico-tilde-llena' : 'ico-pausa'}"></i>
                                <span>${activo ? 'Activo' : 'Pausado'}</span>
                            </button>
                        </td>
                        <td class="texto-derecha" style="white-space:nowrap;">
                            <div class="linea-flex alinear-centro separacion-2">
                                <button type="button" class="boton boton-borde-primario boton-chico relleno-x-2 relleno-y-1 boton-probar-horario" data-id="${regla.id}" data-nombre="${escaparHtml(regla.nombre)}" title="Ejecutar ahora sobre todas las aulas activas">
                                    <i class="icono ico-reproducir"></i> Probar
                                </button>
                                <button type="button" class="boton boton-borde-peligro boton-chico relleno-x-2 relleno-y-1 boton-eliminar-horario" data-id="${regla.id}" data-nombre="${escaparHtml(regla.nombre)}">
                                    <i class="icono ico-basura"></i> Eliminar
                                </button>
                            </div>
                        </td>
                    `;
                    cuerpo.appendChild(fila);
                });

                cuerpo.querySelectorAll('.boton-alternar-horario').forEach(boton => {
                    boton.addEventListener('click', async () => {
                        boton.disabled = true;
                        await fetch('api/horarios.php', {
                            method: 'POST',
                            headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                            body: JSON.stringify({ operacion: 'toggle', id: parseInt(boton.dataset.id, 10), csrf_token: tokenCsrf })
                        });
                        cargarHorarios();
                    });
                });

                cuerpo.querySelectorAll('.boton-probar-horario').forEach(boton => {
                    boton.addEventListener('click', async () => {
                        if (!confirm(`¿Ejecutar ahora la regla '${boton.dataset.nombre}' sobre todas las aulas activas?`)) return;
                        boton.disabled = true;
                        const respuestaExec = await fetch('api/horarios.php', {
                            method: 'POST',
                            headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                            body: JSON.stringify({ operacion: 'ejecutar_ahora', id: parseInt(boton.dataset.id, 10), csrf_token: tokenCsrf })
                        });
                        const datosExec = await respuestaExec.json();
                        const aviso = document.getElementById('avisoFormularioHorario');
                        if (aviso) {
                            aviso.className = datosExec.ok ? 'alerta alerta-exito' : 'alerta alerta-error';
                            aviso.textContent = datosExec.mensaje || datosExec.error || '';
                            setTimeout(() => { aviso.textContent = ''; aviso.className = ''; }, 4000);
                        }
                        boton.disabled = false;
                        cargarAulas();
                        consultarEstado();
                        cargarRegistroEventos();
                    });
                });

                cuerpo.querySelectorAll('.boton-eliminar-horario').forEach(boton => {
                    boton.addEventListener('click', async () => {
                        if (!confirm(`¿Eliminar el horario '${boton.dataset.nombre}'?`)) return;
                        boton.disabled = true;
                        await fetch('api/horarios.php', {
                            method: 'POST',
                            headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                            body: JSON.stringify({ operacion: 'eliminar', id: parseInt(boton.dataset.id, 10), csrf_token: tokenCsrf })
                        });
                        cargarHorarios();
                    });
                });
            }
        } catch (e) {
            console.error('Error al cargar horarios:', e);
        }
    }

    // -------------------------------------------------------------------------
    // 13. REGISTRO DE EVENTOS CON FILTROS Y EXPORTACION CSV (ADMIN)
    // -------------------------------------------------------------------------
    function construirParametrosRegistro() {
        const parametros = new URLSearchParams();
        const valorAula = document.getElementById('filtroRegistroAula')?.value || '';
        const valorEvento = document.getElementById('filtroRegistroEvento')?.value || '';
        const valorTexto = (document.getElementById('filtroRegistroTexto')?.value || '').trim();
        if (valorAula !== '') parametros.set('aula_id', valorAula);
        if (valorEvento !== '') parametros.set('evento', valorEvento);
        if (valorTexto !== '') parametros.set('q', valorTexto);
        return parametros;
    }

    async function cargarRegistroEventos() {
        if (!esAdmin || !cuerpoTablaRegistro) return;

        try {
            const parametros = construirParametrosRegistro();
            const url = 'api/log.php' + (parametros.toString() ? `?${parametros.toString()}` : '');
            const respuesta = await fetch(url);
            const datos = await respuesta.json();

            if (datos.ok && Array.isArray(datos.eventos)) {
                cuerpoTablaRegistro.innerHTML = '';
                if (datos.eventos.length === 0) {
                    cuerpoTablaRegistro.innerHTML = '<tr><td colspan="5" class="texto-centro relleno-y-4 texto-secundario">Sin eventos que coincidan con el filtro</td></tr>';
                    return;
                }

                datos.eventos.forEach(item => {
                    const fila = document.createElement('tr');
                    const textoAula = item.aula_nombre
                        ? escaparHtml(item.aula_nombre)
                        : (item.aula_id ? `Espacio #${item.aula_id}` : 'General');

                    fila.innerHTML = `
                        <td style="white-space:nowrap;">${formatearFechaHora(item.creado_en)}</td>
                        <td><span class="etiqueta-codigo">${textoAula}</span></td>
                        <td><span class="estado-pastilla apagado">${escaparHtml(item.origen)}</span></td>
                        <td><strong>${escaparHtml(item.evento)}</strong></td>
                        <td style="color:var(--texto-secundario);">${escaparHtml(item.detalle || '--')}</td>
                    `;
                    cuerpoTablaRegistro.appendChild(fila);
                });
            }
        } catch (e) {
            console.error('Error al cargar registro de eventos:', e);
        }
    }

    // -------------------------------------------------------------------------
    // 14. NAVEGACION POR PESTANAS DEL PANEL DE ADMINISTRACION
    // -------------------------------------------------------------------------
    function activarPestana(idPestana) {
        botonesPestana.forEach(boton => {
            boton.classList.toggle('activo', boton.dataset.destino === idPestana);
        });
        contenidosPestana.forEach(seccion => {
            seccion.classList.toggle('activo', seccion.id === idPestana);
        });
    }

    botonesPestana.forEach(boton => {
        boton.addEventListener('click', () => {
            const destino = boton.dataset.destino;
            activarPestana(destino);

            if (destino === 'pestana-aulas') { cargarTiposEspacio(); cargarAulas(); }
            if (destino === 'pestana-horarios') cargarHorarios();
            if (destino === 'pestana-usuarios') cargarUsuarios();
            if (destino === 'pestana-registro') cargarRegistroEventos();
        });
    });

    // -------------------------------------------------------------------------
    // 15. ASIGNACION DE EVENTOS A CONTROLES E INICIALIZACION DEL PANEL
    // -------------------------------------------------------------------------
    // Escenas rapidas de 1 clic
    document.querySelectorAll('[data-escena]').forEach(boton => {
        boton.addEventListener('click', () => {
            ejecutarEscenaAula(boton.getAttribute('data-escena'));
        });
    });

    // Iluminacion
    if (botonLucesEncender) botonLucesEncender.addEventListener('click', () => cambiarLuces(1));
    if (botonLucesApagar) botonLucesApagar.addEventListener('click', () => cambiarLuces(0));

    // Aire acondicionado
    if (botonAireEncender) {
        botonAireEncender.addEventListener('click', () => {
            enviarControlAire({
                accion: 'prender',
                temp: preferenciasActuales.prefAireTemp || estadoAire.temp,
                modo: preferenciasActuales.prefAireModo || estadoAire.modo,
                fan: estadoAire.ventilador,
                swing: estadoAire.oscilacion
            });
        });
    }

    if (botonAireApagar) {
        botonAireApagar.addEventListener('click', () => {
            enviarControlAire({ accion: 'apagar' });
        });
    }

    // Proyector multimedia
    if (botonProyectorEncender) botonProyectorEncender.addEventListener('click', () => enviarControlProyector('prender'));
    if (botonProyectorApagar) botonProyectorApagar.addEventListener('click', () => enviarControlProyector('apagar'));

    document.querySelectorAll('[data-proy-fuente]').forEach(boton => {
        boton.addEventListener('click', () => {
            const fuente = boton.getAttribute('data-proy-fuente');
            enviarControlProyector(fuente, { fuente: fuente });
        });
    });

    if (botonProyCongelar) botonProyCongelar.addEventListener('click', () => enviarControlProyector('freeze'));
    if (botonProySilenciarPantalla) botonProySilenciarPantalla.addEventListener('click', () => enviarControlProyector('av_mute'));

    // Control de volumen del proyector con retardo de agrupacion (anti-rebote)
    function programarEnvioVolumen(nivelVolumen) {
        if (temporizadorVolumen) clearTimeout(temporizadorVolumen);
        temporizadorVolumen = setTimeout(() => {
            enviarControlProyector('set_volumen', { valor: nivelVolumen });
        }, 250);
    }

    if (deslizadorProyVol) {
        deslizadorProyVol.addEventListener('input', () => {
            const volumen = parseInt(deslizadorProyVol.value, 10);
            estadoProyector.volumen = volumen;
            if (volumen > 0) volumenPrevioProyector = volumen;
            if (textoVolumenProy) {
                textoVolumenProy.textContent = volumen === 0 ? 'SILENCIO' : `${volumen}%`;
                textoVolumenProy.classList.toggle('silenciado', volumen === 0);
            }
            if (botonProyVolSilencio) {
                botonProyVolSilencio.classList.toggle('activo', volumen === 0);
            }
            document.querySelectorAll('.boton-vol-nivel').forEach(nivel => {
                nivel.classList.toggle('activo', volumen > 0 && parseInt(nivel.dataset.vol, 10) === volumen);
            });
            programarEnvioVolumen(volumen);
        });

        deslizadorProyVol.addEventListener('change', () => {
            if (temporizadorVolumen) clearTimeout(temporizadorVolumen);
            const volumen = parseInt(deslizadorProyVol.value, 10);
            enviarControlProyector('set_volumen', { valor: volumen });
        });
    }

    if (botonProyVolSilencio) {
        botonProyVolSilencio.addEventListener('click', () => {
            if (estadoProyector.volumen > 0) {
                volumenPrevioProyector = estadoProyector.volumen;
                estadoProyector.volumen = 0;
                actualizarVistaProyector();
                enviarControlProyector('set_volumen', { valor: 0 });
            } else {
                const volRestaurado = (volumenPrevioProyector > 0) ? volumenPrevioProyector : 50;
                estadoProyector.volumen = volRestaurado;
                actualizarVistaProyector();
                enviarControlProyector('set_volumen', { valor: volRestaurado });
            }
        });
    }

    if (botonProyVolMenos) {
        botonProyVolMenos.addEventListener('click', () => {
            const nuevoVol = Math.max(0, estadoProyector.volumen - 5);
            estadoProyector.volumen = nuevoVol;
            if (nuevoVol > 0) volumenPrevioProyector = nuevoVol;
            actualizarVistaProyector();
            enviarControlProyector('set_volumen', { valor: nuevoVol });
        });
    }

    if (botonProyVolMas) {
        botonProyVolMas.addEventListener('click', () => {
            const base = (estadoProyector.volumen === 0 && volumenPrevioProyector > 0) ? volumenPrevioProyector : estadoProyector.volumen;
            const nuevoVol = Math.min(100, (base === 0 ? 5 : base + 5));
            estadoProyector.volumen = nuevoVol;
            volumenPrevioProyector = nuevoVol;
            actualizarVistaProyector();
            enviarControlProyector('set_volumen', { valor: nuevoVol });
        });
    }

    document.querySelectorAll('.boton-vol-nivel').forEach(nivel => {
        nivel.addEventListener('click', () => {
            const volumen = parseInt(nivel.dataset.vol, 10);
            estadoProyector.volumen = volumen;
            volumenPrevioProyector = volumen;
            actualizarVistaProyector();
            enviarControlProyector('set_volumen', { valor: volumen });
        });
    });

    // Cambio de aula desde la cabecera (solo admin)
    if (selectorAulaCabecera) {
        selectorAulaCabecera.addEventListener('change', () => {
            aulaActualId = parseInt(selectorAulaCabecera.value, 10);
            localStorage.setItem('control_aula_activa_id', aulaActualId);
            consultarEstado();
            if (esAdmin) cargarAulas();
        });
    }

    // Alta y edicion de espacios fisicos (admin)
    if (formularioAula) {
        formularioAula.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            if (avisoFormularioAula) {
                avisoFormularioAula.textContent = '';
                avisoFormularioAula.className = '';
            }

            const id = parseInt(campoAulaId ? campoAulaId.value : '0', 10);
            const nombreValor = aulaNombre ? aulaNombre.value.trim() : '';
            const datosEnvio = {
                operacion: id > 0 ? 'editar' : 'crear',
                id: id,
                aula_id: id,
                nombre: nombreValor,
                tipo: aulaTipo ? aulaTipo.value : 'Aula',
                usuario: nombreValor,
                password: aulaClave ? aulaClave.value : '',
                clonar_origen_id: 1,
                csrf_token: tokenCsrf
            };

            try {
                const respuesta = await fetch('api/aulas.php', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                    body: JSON.stringify(datosEnvio)
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    if (avisoFormularioAula) {
                        avisoFormularioAula.className = 'alerta alerta-exito';
                        avisoFormularioAula.textContent = datos.mensaje;
                        setTimeout(() => {
                            if (avisoFormularioAula) {
                                avisoFormularioAula.textContent = '';
                                avisoFormularioAula.className = '';
                            }
                        }, 4000);
                    }
                    limpiarFormularioAula();
                    cargarAulas();
                    if (esAdmin) cargarRegistroEventos();
                } else if (avisoFormularioAula) {
                    avisoFormularioAula.className = 'alerta alerta-error';
                    avisoFormularioAula.textContent = datos.error || 'Error al guardar aula';
                }
            } catch (err) {
                if (avisoFormularioAula) {
                    avisoFormularioAula.className = 'alerta alerta-error';
                    avisoFormularioAula.textContent = 'Error de conexión con el ESP32';
                }
            }
        });
    }

    if (botonLimpiarFormularioAula) {
        botonLimpiarFormularioAula.addEventListener('click', limpiarFormularioAula);
    }

    // Apagado general de emergencia en todas las aulas
    if (botonApagarTodasAulas) {
        botonApagarTodasAulas.addEventListener('click', async () => {
            if (!confirm('ATENCIÓN: ¿Confirmás que deseás enviar comandos de apagado a TODAS las aulas activas de la institución?')) {
                return;
            }
            botonApagarTodasAulas.disabled = true;
            await apagarTodoEnAula('todas');
            botonApagarTodasAulas.disabled = false;
        });
    }

    // Apagado selectivo global por tipo de equipo (luces, aires o proyectores)
    document.querySelectorAll('.boton-apagar-servicio').forEach(boton => {
        boton.addEventListener('click', async () => {
            const servicio = boton.dataset.servicio;
            const etiquetas = {
                luces: 'todas las LUCES',
                aire: 'todos los AIRES ACONDICIONADOS',
                proyector: 'todos los PROYECTORES'
            };
            if (!confirm(`¿Confirmás apagar ${etiquetas[servicio] || servicio} en todos los espacios activos?`)) {
                return;
            }
            boton.disabled = true;
            emitirTonoConfirmacion(520, 80);
            try {
                const respuesta = await fetch('api/aulas.php', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                    body: JSON.stringify({ operacion: 'apagar_servicio', servicio, csrf_token: tokenCsrf })
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    if (avisoTableroAulas) {
                        avisoTableroAulas.className = 'alerta alerta-exito';
                        avisoTableroAulas.textContent = datos.mensaje;
                        setTimeout(() => { avisoTableroAulas.textContent = ''; avisoTableroAulas.className = ''; }, 4000);
                    }
                    await cargarAulas();
                    await consultarEstado();
                    if (esAdmin) cargarRegistroEventos();
                } else {
                    alert(datos.error || 'No se pudo completar el apagado selectivo');
                }
            } catch (err) {
                alert('Error de conexión con el ESP32');
            } finally {
                boton.disabled = false;
            }
        });
    });

    // Filtros del tablero multi-aula y clic rapido en tarjetas de resumen
    const filtroTableroTexto = document.getElementById('filtroTableroTexto');
    const filtroTableroTipo = document.getElementById('filtroTableroTipo');
    if (filtroTableroTexto) filtroTableroTexto.addEventListener('input', () => renderizarTableroAulas(listaAulas));
    if (filtroTableroTipo) filtroTableroTipo.addEventListener('change', () => renderizarTableroAulas(listaAulas));

    document.querySelectorAll('[data-filtro-estado]').forEach(boton => {
        boton.addEventListener('click', () => {
            filtroEstadoTablero = boton.getAttribute('data-filtro-estado') || 'todos';
            document.querySelectorAll('[data-filtro-estado]').forEach(b => b.classList.toggle('activo', b === boton));
            renderizarTableroAulas(listaAulas);
        });
    });

    document.querySelectorAll('[data-filtro-resumen]').forEach(tarjeta => {
        tarjeta.addEventListener('click', () => {
            const destino = tarjeta.getAttribute('data-filtro-resumen');
            filtroEstadoTablero = (filtroEstadoTablero === destino) ? 'todos' : destino;
            document.querySelectorAll('[data-filtro-estado]').forEach(b => {
                b.classList.toggle('activo', b.getAttribute('data-filtro-estado') === filtroEstadoTablero);
            });
            renderizarTableroAulas(listaAulas);
        });
    });

    // Formulario de nuevo tipo de espacio
    const formularioTipoEspacio = document.getElementById('formularioTipoEspacio');
    if (formularioTipoEspacio) {
        formularioTipoEspacio.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            const campoNombre = document.getElementById('nuevoTipoNombre');
            const campoIcono = document.getElementById('nuevoTipoIcono');
            const aviso = document.getElementById('avisoTiposEspacio');
            const nombre = (campoNombre?.value || '').trim();
            const icono = campoIcono?.value || 'ico-edificio';
            if (!nombre) return;

            try {
                const respuesta = await fetch('api/tipos_espacio.php', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                    body: JSON.stringify({ operacion: 'crear', nombre, icono, csrf_token: tokenCsrf })
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    if (campoNombre) campoNombre.value = '';
                    if (aviso) {
                        aviso.className = 'alerta alerta-exito';
                        aviso.textContent = datos.mensaje;
                        setTimeout(() => { aviso.textContent = ''; aviso.className = ''; }, 3500);
                    }
                    await cargarTiposEspacio();
                    renderizarTablaAulas(listaAulas);
                    renderizarTableroAulas(listaAulas);
                } else if (aviso) {
                    aviso.className = 'alerta alerta-error';
                    aviso.textContent = datos.error || 'No se pudo agregar el tipo';
                }
            } catch (err) {
                alert('Error de conexión con el ESP32');
            }
        });
    }

    // Formulario de horarios automaticos
    const formularioHorario = document.getElementById('formularioHorario');
    if (formularioHorario) {
        formularioHorario.addEventListener('submit', async (evento) => {
            evento.preventDefault();
            const aviso = document.getElementById('avisoFormularioHorario');
            const datosEnvio = {
                operacion: 'crear',
                nombre: (document.getElementById('horarioNombre')?.value || '').trim(),
                hora: document.getElementById('horarioHora')?.value || '18:30',
                dias: document.getElementById('horarioDias')?.value || '1,2,3,4,5',
                accion: document.getElementById('horarioAccion')?.value || 'todo',
                csrf_token: tokenCsrf
            };
            try {
                const respuesta = await fetch('api/horarios.php', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json', 'X-CSRF-Token': tokenCsrf },
                    body: JSON.stringify(datosEnvio)
                });
                const datos = await respuesta.json();
                if (datos.ok) {
                    formularioHorario.reset();
                    const campoHora = document.getElementById('horarioHora');
                    if (campoHora) campoHora.value = '18:30';
                    if (aviso) {
                        aviso.className = 'alerta alerta-exito';
                        aviso.textContent = datos.mensaje;
                        setTimeout(() => { aviso.textContent = ''; aviso.className = ''; }, 4000);
                    }
                    cargarHorarios();
                    cargarRegistroEventos();
                } else if (aviso) {
                    aviso.className = 'alerta alerta-error';
                    aviso.textContent = datos.error || 'No se pudo guardar el horario';
                }
            } catch (err) {
                alert('Error de conexión con el ESP32');
            }
        });
    }

    // Filtros y exportacion CSV del registro de eventos
    const filtroRegistroAulaEl = document.getElementById('filtroRegistroAula');
    const filtroRegistroEventoEl = document.getElementById('filtroRegistroEvento');
    const filtroRegistroTextoEl = document.getElementById('filtroRegistroTexto');
    const botonExportarRegistroCsv = document.getElementById('botonExportarRegistroCsv');
    let temporizadorBusquedaRegistro = null;

    if (filtroRegistroAulaEl) filtroRegistroAulaEl.addEventListener('change', cargarRegistroEventos);
    if (filtroRegistroEventoEl) filtroRegistroEventoEl.addEventListener('change', cargarRegistroEventos);
    if (filtroRegistroTextoEl) {
        filtroRegistroTextoEl.addEventListener('input', () => {
            if (temporizadorBusquedaRegistro) clearTimeout(temporizadorBusquedaRegistro);
            temporizadorBusquedaRegistro = setTimeout(cargarRegistroEventos, 250);
        });
    }
    if (botonExportarRegistroCsv) {
        botonExportarRegistroCsv.addEventListener('click', () => {
            const parametros = construirParametrosRegistro();
            parametros.set('export', 'csv');
            window.location.href = `api/log.php?${parametros.toString()}`;
        });
    }

    // -------------------------------------------------------------------------
    // 16. CONTROL POR MOVIMIENTO DEL CELULAR (SENSOR ACELEROMETRO)
    //     Lee los ejes X, Y, Z desde DeviceMotionEvent y dispara la accion
    //     elegida en el ESP32 al inclinar de costado (sin activar la linterna
    //     de Motorola) o al agitar el telefono.
    // -------------------------------------------------------------------------
    const botonToggleAcelerometro = document.getElementById('botonToggleAcelerometro');
    const textoBotonAcelerometro = document.getElementById('textoBotonAcelerometro');
    const pastillaAcelerometro = document.getElementById('pastillaAcelerometro');
    const iconoAcelerometro = document.getElementById('iconoAcelerometro');
    const selectorGestoAcel = document.getElementById('selectorGestoAcel');
    const selectorAccionAcel = document.getElementById('selectorAccionAcel');
    const selectorSensibilidadAcel = document.getElementById('selectorSensibilidadAcel');
    const acelEjeX = document.getElementById('acelEjeX');
    const acelEjeY = document.getElementById('acelEjeY');
    const acelEjeZ = document.getElementById('acelEjeZ');
    const acelFuerza = document.getElementById('acelFuerza');
    const barraNivelAcel = document.getElementById('barraNivelAcel');
    const avisoAcelerometro = document.getElementById('avisoAcelerometro');

    let acelerometroActivo = false;
    let usandoAcelerometroNativo = false;
    let recibioLecturaSensor = false;
    let ultimoDisparoAcelMs = 0;
    let ultimaActualizacionUiAcelMs = 0;
    let inicioInclinacionMs = 0;
    let temporizadorSinSensor = null;

    // Recuperar preferencias guardadas del acelerometro
    try {
        const cfgAcel = JSON.parse(localStorage.getItem('control_aula_acel_v1') || '{}');
        if (selectorGestoAcel && cfgAcel.gesto) selectorGestoAcel.value = cfgAcel.gesto;
        if (selectorAccionAcel && cfgAcel.accion) selectorAccionAcel.value = cfgAcel.accion;
        if (selectorSensibilidadAcel && cfgAcel.sensibilidad) selectorSensibilidadAcel.value = cfgAcel.sensibilidad;
    } catch (e) {}

    function guardarConfigAcelerometro() {
        try {
            localStorage.setItem('control_aula_acel_v1', JSON.stringify({
                gesto: selectorGestoAcel?.value || 'inclinacion',
                accion: selectorAccionAcel?.value || 'alternar_luces',
                sensibilidad: selectorSensibilidadAcel?.value || 'normal'
            }));
        } catch (e) {}
    }

    if (selectorGestoAcel) selectorGestoAcel.addEventListener('change', guardarConfigAcelerometro);
    if (selectorAccionAcel) selectorAccionAcel.addEventListener('change', guardarConfigAcelerometro);
    if (selectorSensibilidadAcel) selectorSensibilidadAcel.addEventListener('change', guardarConfigAcelerometro);

    // Ejecuta la accion configurada en el ESP32 cuando el acelerometro detecta el gesto
    async function dispararAccionAcelerometro() {
        const ahora = Date.now();
        if (ahora - ultimoDisparoAcelMs < 2400) return; // Bloqueo anti-rebote de 2.4 segundos
        ultimoDisparoAcelMs = ahora;
        inicioInclinacionMs = 0;

        const accion = selectorAccionAcel?.value || 'alternar_luces';
        emitirTonoConfirmacion(980, 90);
        if (navigator.vibrate) {
            try { navigator.vibrate([60, 40, 60]); } catch (e) {}
        }

        if (pastillaAcelerometro) {
            pastillaAcelerometro.className = 'estado-pastilla encendido';
            pastillaAcelerometro.textContent = 'DISPARADO';
            setTimeout(() => {
                if (acelerometroActivo && pastillaAcelerometro) {
                    pastillaAcelerometro.textContent = 'ESCUCHANDO';
                }
            }, 1400);
        }

        if (accion === 'alternar_luces') {
            const nuevoEstado = estadoLucesActual ? 0 : 1;
            if (avisoAcelerometro) {
                avisoAcelerometro.textContent = `Gesto detectado: enviando orden para ${nuevoEstado === 1 ? 'encender' : 'apagar'} las luces...`;
            }
            await cambiarLuces(nuevoEstado);
        } else if (accion === 'modo_proyeccion') {
            if (avisoAcelerometro) avisoAcelerometro.textContent = 'Gesto detectado: activando Modo Proyección...';
            await ejecutarEscenaAula('modo_proyeccion');
        } else if (accion === 'cerrar_aula') {
            if (avisoAcelerometro) avisoAcelerometro.textContent = 'Gesto detectado: ejecutando Cerrar Aula...';
            await ejecutarEscenaAula('cerrar_aula');
        }
    }

    // Procesa los 3 ejes X, Y, Z provenientes tanto del puente nativo Android como del navegador
    function procesarLecturaAcelerometro(x, y, z) {
        if (!acelerometroActivo) return;
        const magnitud = Math.sqrt(x * x + y * y + z * z);

        if (x !== 0 || y !== 0 || z !== 0) {
            recibioLecturaSensor = true;
            if (temporizadorSinSensor) {
                clearTimeout(temporizadorSinSensor);
                temporizadorSinSensor = null;
            }
        }

        const gesto = selectorGestoAcel?.value || 'inclinacion';
        const sensibilidad = selectorSensibilidadAcel?.value || 'normal';

        // Umbrales segun sensibilidad elegida
        const umbralesSacudida = { suave: 15.0, normal: 19.0, fuerte: 24.0 };
        const umbralesInclinacion = { suave: 6.2, normal: 7.4, fuerte: 8.5 };
        const umbralSac = umbralesSacudida[sensibilidad] || 19.0;
        const umbralInc = umbralesInclinacion[sensibilidad] || 7.4;

        // Actualizar indicadores visuales cada ~90ms para fluidez sin recargar CPU
        const ahora = Date.now();
        if (ahora - ultimaActualizacionUiAcelMs >= 90) {
            ultimaActualizacionUiAcelMs = ahora;
            if (acelEjeX) acelEjeX.textContent = x.toFixed(1);
            if (acelEjeY) acelEjeY.textContent = y.toFixed(1);
            if (acelEjeZ) acelEjeZ.textContent = z.toFixed(1);
            if (acelFuerza) acelFuerza.textContent = `${magnitud.toFixed(1)} m/s²`;
            if (barraNivelAcel) {
                const porcentaje = gesto === 'inclinacion'
                    ? Math.min(100, Math.round((Math.abs(x) / umbralInc) * 100))
                    : Math.min(100, Math.round((Math.max(0, magnitud - 9.8) / (umbralSac - 9.8)) * 100));
                barraNivelAcel.style.width = `${porcentaje}%`;
                barraNivelAcel.style.backgroundColor = porcentaje >= 90 ? 'var(--color-exito)' : 'var(--color-primario)';
            }
        }

        // Evaluacion del gesto seleccionado
        if (gesto === 'sacudida') {
            if (magnitud >= umbralSac) {
                dispararAccionAcelerometro();
            }
        } else {
            // Modo inclinacion lateral sostenida (~450ms): no dispara la linterna de Motorola
            if (Math.abs(x) >= umbralInc) {
                if (inicioInclinacionMs === 0) {
                    inicioInclinacionMs = ahora;
                } else if (ahora - inicioInclinacionMs >= 450) {
                    dispararAccionAcelerometro();
                }
            } else {
                inicioInclinacionMs = 0;
            }
        }
    }

    // Punto de entrada invocado directamente por MainActivity.java (App Android nativa)
    window.__recibirAcelerometroNativo = function (x, y, z) {
        procesarLecturaAcelerometro(Number(x || 0), Number(y || 0), Number(z || 0));
    };

    // Manejador de lecturas del acelerometro en navegadores web (DeviceMotionEvent)
    function manejarMovimientoDispositivo(evento) {
        if (!acelerometroActivo) return;
        const datosAcel = evento.accelerationIncludingGravity || evento.acceleration;
        if (!datosAcel) return;
        procesarLecturaAcelerometro(
            Number(datosAcel.x || 0),
            Number(datosAcel.y || 0),
            Number(datosAcel.z || 0)
        );
    }

    function desactivarAcelerometro() {
        acelerometroActivo = false;
        inicioInclinacionMs = 0;
        if (usandoAcelerometroNativo && window.AndroidApp && typeof window.AndroidApp.detenerAcelerometro === 'function') {
            try { window.AndroidApp.detenerAcelerometro(); } catch (e) {}
        }
        usandoAcelerometroNativo = false;
        window.removeEventListener('devicemotion', manejarMovimientoDispositivo);
        if (temporizadorSinSensor) {
            clearTimeout(temporizadorSinSensor);
            temporizadorSinSensor = null;
        }
        if (pastillaAcelerometro) {
            pastillaAcelerometro.className = 'estado-pastilla apagado';
            pastillaAcelerometro.textContent = 'INACTIVO';
        }
        if (iconoAcelerometro) iconoAcelerometro.classList.remove('aire-encendido');
        if (textoBotonAcelerometro) textoBotonAcelerometro.textContent = 'Activar Acelerómetro';
        if (barraNivelAcel) barraNivelAcel.style.width = '0%';
        if (avisoAcelerometro) {
            avisoAcelerometro.textContent = 'Sensor detenido. Activá el acelerómetro cuando quieras operar el aula por movimiento.';
        }
    }

    async function activarAcelerometro() {
        // 1. Prioridad maxima: usar el acelerometro fisico nativo si estamos en ControlAula.apk
        if (window.AndroidApp && typeof window.AndroidApp.iniciarAcelerometro === 'function') {
            const iniciado = window.AndroidApp.iniciarAcelerometro();
            if (!iniciado) {
                if (avisoAcelerometro) avisoAcelerometro.textContent = 'Este teléfono Android no dispone de sensor acelerómetro físico.';
                return;
            }
            acelerometroActivo = true;
            usandoAcelerometroNativo = true;
            recibioLecturaSensor = false;
            inicioInclinacionMs = 0;
        } else {
            // 2. Respaldo para navegadores web (Chrome, Firefox, Safari)
            if (typeof window.DeviceMotionEvent === 'undefined') {
                if (avisoAcelerometro) {
                    avisoAcelerometro.textContent = window.AndroidApp
                        ? 'Actualizá ControlAula.apk a la nueva versión para habilitar el acelerómetro nativo en Android.'
                        : 'Este navegador o computadora no dispone de sensor acelerómetro.';
                }
                return;
            }

            if (typeof window.DeviceMotionEvent.requestPermission === 'function') {
                try {
                    const permiso = await window.DeviceMotionEvent.requestPermission();
                    if (permiso !== 'granted') {
                        if (avisoAcelerometro) avisoAcelerometro.textContent = 'Permiso de sensor de movimiento denegado por el usuario.';
                        return;
                    }
                } catch (err) {
                    if (avisoAcelerometro) avisoAcelerometro.textContent = 'No se pudo solicitar permiso del acelerómetro en este navegador.';
                    return;
                }
            }

            acelerometroActivo = true;
            usandoAcelerometroNativo = false;
            recibioLecturaSensor = false;
            inicioInclinacionMs = 0;
            window.addEventListener('devicemotion', manejarMovimientoDispositivo);
        }

        if (pastillaAcelerometro) {
            pastillaAcelerometro.className = 'estado-pastilla encendido';
            pastillaAcelerometro.textContent = 'ESCUCHANDO';
        }
        if (iconoAcelerometro) iconoAcelerometro.classList.add('aire-encendido');
        if (textoBotonAcelerometro) textoBotonAcelerometro.textContent = 'Desactivar Acelerómetro';
        if (avisoAcelerometro) {
            const modoTxt = (selectorGestoAcel?.value === 'sacudida')
                ? 'Agitá el celular para ejecutar la acción elegida.'
                : 'Incliná el celular de costado medio segundo para ejecutar la acción elegida.';
            const origenTxt = usandoAcelerometroNativo ? 'Sensor nativo Android activo.' : 'Sensor activo.';
            avisoAcelerometro.textContent = `${origenTxt} ${modoTxt}`;
        }

        // Avisar si tras 2 segundos el navegador no entrego datos (ej. PC o Chrome en HTTP sin permiso)
        temporizadorSinSensor = setTimeout(() => {
            if (acelerometroActivo && !recibioLecturaSensor && avisoAcelerometro) {
                avisoAcelerometro.textContent = 'Sin lecturas del acelerómetro. Si estás en una PC no tiene sensor; si estás en Chrome de Android en http://, habilitá el origen en chrome://flags/#unsafely-treat-insecure-origin-as-secure o instalá ControlAula.apk.';
            }
        }, 2000);
    }

    if (botonToggleAcelerometro) {
        botonToggleAcelerometro.addEventListener('click', () => {
            emitirTonoConfirmacion(760, 45);
            if (acelerometroActivo) {
                desactivarAcelerometro();
            } else {
                activarAcelerometro();
            }
        });
    }

    // Arranque inicial: carga de aulas y sincronizacion periodica de estado
    cargarAulas().then(() => {
        consultarEstado();
        iniciarTemporizadorConsulta();
    });

    // Inicializacion de modulos exclusivos del rol administrador
    if (esAdmin) {
        limpiarFormularioUsuario();
        limpiarFormularioAula();
        cargarTiposEspacio();
        cargarHorarios();
        cargarUsuarios();
        cargarRegistroEventos();

        setInterval(() => {
            const pestanaActiva = document.querySelector('.contenido-pestana.activo');
            if (pestanaActiva && pestanaActiva.id === 'pestana-aulas') cargarAulas();
            if (pestanaActiva && pestanaActiva.id === 'pestana-horarios') cargarHorarios();
            if (pestanaActiva && pestanaActiva.id === 'pestana-registro') cargarRegistroEventos();
        }, 6000);
    }

})();
