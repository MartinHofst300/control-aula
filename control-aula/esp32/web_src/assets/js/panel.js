/**
 * ============================================================================
 * LOGICA CLIENTE PRINCIPAL - CONTROL DE AULA v4.0 (ESP32 AUTONOMO)
 * Navegacion espacial adaptable (Escritorio / Movil / APK), controles de aula
 * orientados a estado real, gestor multimarca de codigos infrarrojos con
 * clonacion en vivo (KY-022 -> GPIO 18) y sensor acelerometro nativo/web.
 * ============================================================================
 */
(function () {
    'use strict';

    // ------------------------------------------------------------------------
    // 1. METADATOS DE SESION Y ESTADO EN MEMORIA
    // ------------------------------------------------------------------------
    const tokenCsrf = document.querySelector('meta[name="token-csrf"]')?.content || '';
    const rolUsuario = document.querySelector('meta[name="rol-usuario"]')?.content || window.ROL_USUARIO || 'aula';
    const idUsuarioActual = parseInt(document.querySelector('meta[name="id-usuario"]')?.content || '0', 10);
    const idAulaSesion = parseInt(document.querySelector('meta[name="id-aula-usuario"]')?.content || String(window.AULA_SESION_ID || 1), 10);
    const esAdmin = (rolUsuario === 'admin');

    let aulaActualId = idAulaSesion > 0 ? idAulaSesion : 1;
    let vistaActivaId = 'vista-aula';

    let estadoLucesActual = 0;
    const estadoAire = { encendido: false, temp: 24, modo: 'frio', fan: 'auto', marca: 'BGH / Star', proto: 'COOLIX' };
    const estadoProy = { encendido: false, fuente: 'hdmi1', congelado: false, silencio: false, marca: 'Epson', proto: 'EPSON_NEC' };

    let cacheAulas = [];
    let cacheTipos = [];
    let cachePerfilesIr = [];
    let cacheCapturasIr = [];
    let filtroEstadoEspacios = 'todos';

    // Estado de clonacion infrarroja en vivo (KY-022)
    let temporizadorEscuchaIr = null;
    let campoDestinoEscuchaIr = null;
    let ultimoIdCapturaConocido = 0;

    // Estado del sensor acelerometro
    const CLAVE_ACEL = 'control_aula_acel_v2';
    let acelerometroActivo = false;
    let usandoAcelerometroNativo = false;
    let recibioLecturaSensor = false;
    let ultimoDisparoAcelMs = 0;
    let inicioInclinacionMs = 0;
    let ultimaActualizacionUiAcelMs = 0;
    let temporizadorSinSensor = null;

    // ------------------------------------------------------------------------
    // 2. UTILIDADES GENERALES, AUDIO Y AVISOS FLOTANTES (TOASTS)
    // ------------------------------------------------------------------------
    function escaparHtml(texto) {
        const div = document.createElement('div');
        div.textContent = String(texto ?? '');
        return div.innerHTML;
    }

    function emitirTono(frecuencia = 820, duracionMs = 45) {
        try {
            const Ctx = window.AudioContext || window.webkitAudioContext;
            if (!Ctx) return;
            const ctx = emitirTono._ctx || (emitirTono._ctx = new Ctx());
            if (ctx.state === 'suspended') ctx.resume();
            const osc = ctx.createOscillator();
            const gan = ctx.createGain();
            osc.type = 'sine';
            osc.frequency.value = frecuencia;
            gan.gain.setValueAtTime(0.05, ctx.currentTime);
            gan.gain.exponentialRampToValueAtTime(0.001, ctx.currentTime + duracionMs / 1000);
            osc.connect(gan);
            gan.connect(ctx.destination);
            osc.start();
            osc.stop(ctx.currentTime + duracionMs / 1000);
        } catch (e) {}
    }

    function mostrarAviso(mensaje, tipo = 'normal') {
        const cont = document.getElementById('contenedorAvisos');
        if (!cont || !mensaje) return;
        const nodo = document.createElement('div');
        nodo.className = 'aviso-flotante' + (tipo === 'error' ? ' error' : (tipo === 'exito' ? ' exito' : ''));
        nodo.textContent = mensaje;
        cont.appendChild(nodo);
        setTimeout(() => {
            nodo.style.opacity = '0';
            setTimeout(() => nodo.remove(), 220);
        }, 2800);
    }

    async function peticionJson(url, opciones = {}) {
        const cfg = Object.assign({ cache: 'no-store', headers: {} }, opciones);
        if (cfg.method === 'POST') {
            cfg.headers['Content-Type'] = 'application/json';
            cfg.headers['X-CSRF-Token'] = tokenCsrf;
        }
        const resp = await fetch(url, cfg);
        if (resp.status === 401) {
            window.location.href = 'login.php';
            throw new Error('Sesión expirada');
        }
        return resp.json();
    }

    // ------------------------------------------------------------------------
    // 3. NAVEGACION ESPACIAL POR VISTAS Y MODALES
    // ------------------------------------------------------------------------
    function cambiarVista(idDestino) {
        const seccion = document.getElementById(idDestino);
        if (!seccion) return;
        vistaActivaId = idDestino;

        document.querySelectorAll('.vista-app').forEach(v => v.classList.toggle('activa', v.id === idDestino));
        document.querySelectorAll('[data-ir-vista]').forEach(btn => {
            if (btn.classList.contains('item-nav') || btn.classList.contains('tab-movil')) {
                btn.classList.toggle('activo', btn.dataset.irVista === idDestino);
            }
        });

        window.scrollTo({ top: 0, behavior: 'smooth' });

        if (esAdmin) {
            if (idDestino === 'vista-espacios') cargarAulas();
            else if (idDestino === 'vista-infrarrojo') cargarPerfilesIr();
            else if (idDestino === 'vista-horarios') cargarHorarios();
            else if (idDestino === 'vista-sistema') {
                cargarRegistroEventos();
                cargarUsuarios();
                cargarEstadoRedWifi();
            }
        }
    }

    document.querySelectorAll('[data-ir-vista]').forEach(btn => {
        btn.addEventListener('click', () => cambiarVista(btn.dataset.irVista));
    });

    // Confirmacion personalizada (reemplaza confirm() nativo del navegador)
    let resolverConfirmacion = null;

    function pedirConfirmacion({ titulo = 'Confirmar acción', mensaje = '¿Estás seguro?', textoConfirmar = 'Confirmar', peligro = false } = {}) {
        return new Promise((resolve) => {
            const modal = document.getElementById('modalConfirmacion');
            if (!modal) {
                resolve(window.confirm(mensaje));
                return;
            }
            if (resolverConfirmacion) resolverConfirmacion(false);
            resolverConfirmacion = resolve;

            const elTit = document.getElementById('confirmacionTitulo');
            const elMsg = document.getElementById('confirmacionMensaje');
            const btnOk = document.getElementById('botonConfirmarAceptar');
            const elIco = document.getElementById('confirmacionIcono');

            if (elTit) elTit.textContent = titulo;
            if (elMsg) elMsg.textContent = mensaje;
            if (btnOk) {
                btnOk.textContent = textoConfirmar;
                btnOk.className = 'boton ' + (peligro ? 'boton-peligro' : 'boton-primario');
            }
            if (elIco) elIco.classList.toggle('peligro', Boolean(peligro));

            abrirModal('modalConfirmacion');
        });
    }

    function finalizarConfirmacion(aceptado) {
        const fn = resolverConfirmacion;
        resolverConfirmacion = null;
        cerrarModal('modalConfirmacion');
        if (fn) fn(Boolean(aceptado));
    }

    document.getElementById('botonConfirmarAceptar')?.addEventListener('click', () => finalizarConfirmacion(true));
    document.getElementById('botonConfirmarCancelar')?.addEventListener('click', () => finalizarConfirmacion(false));
    document.getElementById('modalConfirmacion')?.addEventListener('click', (e) => {
        if (e.target.id === 'modalConfirmacion') finalizarConfirmacion(false);
    });

    // Confirmacion obligatoria antes de cerrar sesion
    document.querySelectorAll('.accion-cerrar-sesion').forEach(enlace => {
        enlace.addEventListener('click', async (e) => {
            e.preventDefault();
            const destino = enlace.getAttribute('href') || 'logout.php';
            const ok = await pedirConfirmacion({
                titulo: 'Cerrar sesión',
                mensaje: '¿Seguro que querés salir de tu cuenta?',
                textoConfirmar: 'Sí, salir',
                peligro: true
            });
            if (ok) window.location.href = destino;
        });
    });

    document.getElementById('botonVolverEspacios')?.addEventListener('click', () => cambiarVista('vista-espacios'));

    // Selector de equipo dentro del Control Remoto (Luces / Aire / Proyector)
    function cambiarModoRemoto(modo) {
        document.querySelectorAll('.remoto-modo-btn').forEach(b => {
            const act = (b.dataset.modoRemoto === modo);
            b.classList.toggle('activo', act);
            b.setAttribute('aria-selected', act ? 'true' : 'false');
        });
        document.querySelectorAll('.remoto-panel-equipo').forEach(p => {
            p.classList.toggle('activo', p.dataset.panelRemoto === modo);
        });
    }

    document.querySelectorAll('[data-modo-remoto]').forEach(btn => {
        btn.addEventListener('click', () => {
            emitirTono(720, 30);
            cambiarModoRemoto(btn.dataset.modoRemoto);
        });
    });

    // Subvistas dentro de Sistema (Registro / Administradores / Red ESP32)
    document.querySelectorAll('[data-subvista-sis]').forEach(btn => {
        btn.addEventListener('click', () => {
            const dest = btn.dataset.subvistaSis;
            document.querySelectorAll('[data-subvista-sis]').forEach(b => b.classList.toggle('activo', b === btn));
            document.querySelectorAll('.subvista-sistema').forEach(p => {
                p.style.display = (p.id === dest) ? '' : 'none';
            });
            if (dest === 'sis-red') cargarEstadoRedWifi();
            if (dest === 'sis-admins') cargarUsuarios();
            if (dest === 'sis-registro') cargarRegistroEventos();
        });
    });

    function abrirModal(idModal) {
        const m = document.getElementById(idModal);
        if (!m) return;
        m.classList.add('abierto');
        m.setAttribute('aria-hidden', 'false');
        document.body.classList.add('modal-abierto');
    }

    function cerrarModal(idModal) {
        const m = document.getElementById(idModal);
        if (!m) return;
        m.classList.remove('abierto');
        m.setAttribute('aria-hidden', 'true');
        if (idModal === 'modalPerfilIr') detenerEscuchaIr();
        if (!document.querySelector('.modal-fondo.abierto')) {
            document.body.classList.remove('modal-abierto');
        }
    }

    document.querySelectorAll('[data-cerrar-modal]').forEach(btn => {
        btn.addEventListener('click', () => cerrarModal(btn.dataset.cerrarModal));
    });

    document.querySelectorAll('.modal-fondo').forEach(fondo => {
        fondo.addEventListener('click', (e) => {
            if (e.target === fondo) cerrarModal(fondo.id);
        });
    });

    document.addEventListener('keydown', (e) => {
        if (e.key === 'Escape') {
            if (resolverConfirmacion) {
                finalizarConfirmacion(false);
                return;
            }
            document.querySelectorAll('.modal-fondo.abierto').forEach(m => cerrarModal(m.id));
        }
    });

    // ------------------------------------------------------------------------
    // 4. PREFERENCIAS VISUALES Y ACCESIBILIDAD
    // ------------------------------------------------------------------------
    const CLAVE_PREFS = 'control_aula_prefs_v3';
    const PREFS_BASE = {
        tema: 'claro',
        acento: 'azul',
        colorPersonalizado: '#2563eb',
        unidadTemp: 'C',
        escalaPct: 100,
        densidad: 'comoda',
        altoContraste: false,
        reducirAnimaciones: false
    };

    function leerPreferencias() {
        try {
            const local = JSON.parse(localStorage.getItem(CLAVE_PREFS) || '{}');
            return Object.assign({}, PREFS_BASE, window.PREFS_SERVIDOR_DB || {}, local);
        } catch (e) {
            return Object.assign({}, PREFS_BASE);
        }
    }

    let preferencias = leerPreferencias();

    function formatearTemperatura(celsius) {
        const c = Number(celsius || 24);
        if (preferencias.unidadTemp === 'F') {
            return Math.round((c * 9) / 5 + 32) + '°F';
        }
        return c + '°C';
    }

    function aplicarPreferencias(guardarRemoto = false) {
        const raiz = document.documentElement;
        let temaEfectivo = preferencias.tema || 'claro';
        if (temaEfectivo === 'auto') {
            temaEfectivo = (window.matchMedia && window.matchMedia('(prefers-color-scheme: light)').matches) ? 'claro' : 'oscuro';
        }
        raiz.setAttribute('data-tema', temaEfectivo);
        raiz.setAttribute('data-acento', preferencias.acento || 'azul');
        raiz.setAttribute('data-densidad', preferencias.densidad || 'comoda');
        raiz.setAttribute('data-contraste', preferencias.altoContraste ? 'alto' : 'normal');
        raiz.setAttribute('data-movimiento', preferencias.reducirAnimaciones ? 'reducido' : 'normal');

        const escala = Math.max(85, Math.min(125, parseInt(preferencias.escalaPct, 10) || 100));
        raiz.style.setProperty('--escala-interfaz', (escala / 100).toFixed(2));

        if (preferencias.acento === 'personalizado' && preferencias.colorPersonalizado) {
            raiz.style.setProperty('--color-primario', preferencias.colorPersonalizado);
            raiz.style.setProperty('--color-primario-hover', preferencias.colorPersonalizado);
            raiz.style.setProperty('--texto-destacado', preferencias.colorPersonalizado);
        } else {
            raiz.style.removeProperty('--color-primario');
            raiz.style.removeProperty('--color-primario-hover');
            raiz.style.removeProperty('--texto-destacado');
        }

        // Actualizar icono de cambio rapido de tema en barra superior
        const icoTema = document.getElementById('iconoTemaRapido');
        if (icoTema) {
            icoTema.removeAttribute('data-icono-listo');
            icoTema.className = 'icono ' + (temaEfectivo === 'oscuro' ? 'ico-sol' : 'ico-luna');
            if (window.__dibujarIconos) window.__dibujarIconos(icoTema.parentElement);
        }

        // Sincronizar controles en la vista Ajustes
        document.querySelectorAll('[data-pref-tema]').forEach(b => b.classList.toggle('activo', b.dataset.prefTema === preferencias.tema));
        document.querySelectorAll('[data-pref-acento]').forEach(b => b.classList.toggle('activo', b.dataset.prefAcento === preferencias.acento));
        document.querySelectorAll('[data-pref-unidad-temp]').forEach(b => b.classList.toggle('activo', b.dataset.prefUnidadTemp === preferencias.unidadTemp));
        document.querySelectorAll('[data-pref-densidad]').forEach(b => b.classList.toggle('activo', b.dataset.prefDensidad === preferencias.densidad));

        const lblEscala = document.getElementById('etiquetaEscalaPorcentaje');
        if (lblEscala) lblEscala.textContent = escala + '%';
        const rngEscala = document.getElementById('deslizadorEscalaTexto');
        if (rngEscala) rngEscala.value = String(escala);
        const chkContraste = document.getElementById('casillaAltoContraste');
        if (chkContraste) chkContraste.checked = Boolean(preferencias.altoContraste);
        const chkAnim = document.getElementById('casillaReducirAnim');
        if (chkAnim) chkAnim.checked = Boolean(preferencias.reducirAnimaciones);
        const inpColor = document.getElementById('campoColorPersonalizado');
        if (inpColor && preferencias.colorPersonalizado) inpColor.value = preferencias.colorPersonalizado;

        const descInicio = document.getElementById('descIniciarClase');
        if (descInicio) descInicio.textContent = 'Luz + Aire ' + formatearTemperatura(24);

        renderizarVistaAire();

        try { localStorage.setItem(CLAVE_PREFS, JSON.stringify(preferencias)); } catch (e) {}

        if (guardarRemoto) {
            peticionJson('api/preferencias.php', {
                method: 'POST',
                body: JSON.stringify({ preferencias, csrf_token: tokenCsrf })
            }).catch(() => {});
        }
    }

    document.getElementById('botonTemaRapido')?.addEventListener('click', () => {
        const actual = document.documentElement.getAttribute('data-tema') || 'claro';
        preferencias.tema = (actual === 'oscuro') ? 'claro' : 'oscuro';
        emitirTono(740, 35);
        aplicarPreferencias(true);
    });

    document.querySelectorAll('[data-pref-tema]').forEach(btn => {
        btn.addEventListener('click', () => { preferencias.tema = btn.dataset.prefTema; aplicarPreferencias(true); });
    });
    document.querySelectorAll('[data-pref-acento]').forEach(btn => {
        btn.addEventListener('click', () => { preferencias.acento = btn.dataset.prefAcento; aplicarPreferencias(true); });
    });
    document.querySelectorAll('[data-pref-unidad-temp]').forEach(btn => {
        btn.addEventListener('click', () => { preferencias.unidadTemp = btn.dataset.prefUnidadTemp; aplicarPreferencias(true); });
    });
    document.querySelectorAll('[data-pref-densidad]').forEach(btn => {
        btn.addEventListener('click', () => { preferencias.densidad = btn.dataset.prefDensidad; aplicarPreferencias(true); });
    });
    document.getElementById('campoColorPersonalizado')?.addEventListener('input', (e) => {
        preferencias.acento = 'personalizado';
        preferencias.colorPersonalizado = e.target.value;
        aplicarPreferencias(true);
    });
    document.getElementById('deslizadorEscalaTexto')?.addEventListener('input', (e) => {
        preferencias.escalaPct = parseInt(e.target.value, 10) || 100;
        aplicarPreferencias(false);
    });
    document.getElementById('deslizadorEscalaTexto')?.addEventListener('change', () => aplicarPreferencias(true));
    document.getElementById('casillaAltoContraste')?.addEventListener('change', (e) => {
        preferencias.altoContraste = e.target.checked;
        aplicarPreferencias(true);
    });
    document.getElementById('casillaReducirAnim')?.addEventListener('change', (e) => {
        preferencias.reducirAnimaciones = e.target.checked;
        aplicarPreferencias(true);
    });
    document.getElementById('botonRestablecerApariencia')?.addEventListener('click', () => {
        preferencias = Object.assign({}, PREFS_BASE);
        try { localStorage.removeItem(CLAVE_PREFS); } catch (e) {}
        aplicarPreferencias(false);
        peticionJson('api/preferencias.php', {
            method: 'POST',
            body: JSON.stringify({ reset: 1, csrf_token: tokenCsrf })
        }).catch(() => {});
        mostrarAviso('Diseño original restablecido', 'exito');
    });

    // ------------------------------------------------------------------------
    // 5. RENDERIZADO Y CONTROL EN TIEMPO REAL DEL AULA (#vista-aula)
    // ------------------------------------------------------------------------
    function parpadearLedRemoto() {
        const led = document.getElementById('ledEmisorRemoto');
        if (!led) return;
        led.classList.add('transmitiendo');
        clearTimeout(parpadearLedRemoto._t);
        parpadearLedRemoto._t = setTimeout(() => led.classList.remove('transmitiendo'), 280);
    }

    function renderizarVistaLuces() {
        const ficha = document.getElementById('tarjetaLuces');
        const sw = document.getElementById('interruptorLuces');
        const btnOn = document.getElementById('botonLucesEncender');
        const btnOff = document.getElementById('botonLucesApagar');
        const sub = document.getElementById('estadoTextoLuces');
        const disp = document.getElementById('dispEstadoLuz');
        const acc = document.getElementById('accionTextoLuces');
        const ico = document.querySelector('#iconoLuces i');
        const enc = Boolean(estadoLucesActual);

        if (ficha) ficha.classList.toggle('encendido', enc);
        if (disp) disp.classList.toggle('activo-luz', enc);
        if (sw) sw.setAttribute('aria-checked', enc ? 'true' : 'false');
        if (btnOn) btnOn.disabled = enc;
        if (btnOff) btnOff.disabled = !enc;
        if (sub) sub.textContent = enc ? 'Encendida' : 'Apagada';
        if (acc) acc.textContent = enc ? 'Apagar luces' : 'Encender luces';
        if (ico) {
            ico.removeAttribute('data-icono-listo');
            ico.className = 'icono ' + (enc ? 'ico-lampara-llena' : 'ico-lampara');
            if (window.__dibujarIconos) window.__dibujarIconos(ico.parentElement);
        }
    }

    function renderizarVistaAire() {
        const ficha = document.getElementById('tarjetaAire');
        const sub = document.getElementById('subtituloEstadoAire');
        const disp = document.getElementById('dispEstadoAire');
        const marcaEl = document.getElementById('textoEquipoAire');
        const btnOn = document.getElementById('botonAireEncender');
        const btnOff = document.getElementById('botonAireApagar');

        if (ficha) {
            ficha.classList.toggle('encendido', estadoAire.encendido);
            ficha.classList.add('modo-frio');
            ficha.classList.remove('modo-calor');
        }
        if (disp) disp.classList.toggle('activo-aire', estadoAire.encendido);
        if (marcaEl) marcaEl.textContent = estadoAire.marca || 'BGH / Star';
        if (sub) {
            sub.textContent = estadoAire.encendido ? formatearTemperatura(24) : 'Apagado';
        }
        // En IR (lazo abierto) ambos botones quedan siempre activos para poder
        // reenviar la senal si el equipo no la recibio o se opero con el control fisico.
        if (btnOn) btnOn.disabled = false;
        if (btnOff) btnOff.disabled = false;
    }

    function renderizarVistaProyector() {
        const ficha = document.getElementById('tarjetaProyector');
        const sw = document.getElementById('interruptorProyector');
        const btnOn = document.getElementById('botonProyEncender');
        const btnOff = document.getElementById('botonProyApagar');
        const panel = document.getElementById('cuerpoControlesProy');
        const sub = document.getElementById('subtituloEstadoProy');
        const disp = document.getElementById('dispEstadoProy');
        const marcaEl = document.getElementById('textoEquipoProy');
        const btnFreeze = document.getElementById('botonProyCongelar');
        const btnMute = document.getElementById('botonProySilenciarPantalla');

        if (ficha) ficha.classList.toggle('encendido', estadoProy.encendido);
        if (disp) disp.classList.toggle('activo-proy', estadoProy.encendido);
        if (sw) sw.setAttribute('aria-checked', estadoProy.encendido ? 'true' : 'false');
        // Nunca bloquear encendido/apagado ni controles de proyector en IR
        if (btnOn) btnOn.disabled = false;
        if (btnOff) btnOff.disabled = false;
        if (panel) panel.classList.remove('inactivo');
        if (marcaEl) marcaEl.textContent = estadoProy.marca || 'Epson';

        if (sub) {
            if (!estadoProy.encendido) {
                sub.textContent = 'Apagado';
            } else {
                const extras = [];
                extras.push(estadoProy.fuente.toUpperCase());
                if (estadoProy.congelado) extras.push('Pausa');
                if (estadoProy.silencio) extras.push('Negro');
                sub.textContent = extras.join(' · ');
            }
        }

        document.querySelectorAll('[data-proy-fuente]').forEach(b => b.classList.toggle('activo', b.dataset.proyFuente === estadoProy.fuente));
        if (btnFreeze) btnFreeze.classList.toggle('activo', estadoProy.congelado);
        if (btnMute) btnMute.classList.toggle('activo', estadoProy.silencio);
    }

    async function consultarEstado() {
        try {
            const url = esAdmin ? `api/estado.php?aula_id=${aulaActualId}` : 'api/estado.php';
            const datos = await peticionJson(url);
            if (!datos.ok) return;

            // Indicador de enlace en barra superior (claro y sin falsas alarmas rojas en aulas virtuales)
            const pildora = document.getElementById('insigniaConexion');
            const txtCon = document.getElementById('textoConexion');
            if (pildora && txtCon) {
                if (datos.esp32_online) {
                    pildora.className = 'pildora-enlace en-linea';
                    txtCon.textContent = 'En línea';
                } else {
                    pildora.className = 'pildora-enlace modo-virtual';
                    txtCon.textContent = 'Virtual';
                }
            }

            if (datos.hora_servidor) {
                const s = String(datos.hora_servidor);
                const hhmm = s.length >= 16 ? s.slice(11, 16) : s.slice(0, 5);
                const rel = document.querySelector('#insigniaHoraServidor span');
                if (rel) rel.textContent = 'Hora: ' + hhmm;
            }

            estadoLucesActual = datos.luces ? 1 : 0;
            renderizarVistaLuces();

            estadoAire.encendido = Boolean(datos.aire_encendido);
            if (datos.aire_temp) estadoAire.temp = parseInt(datos.aire_temp, 10);
            if (datos.aire_modo) estadoAire.modo = datos.aire_modo;
            if (datos.aire_fan) estadoAire.fan = datos.aire_fan;
            if (datos.hardware?.marca_aire) estadoAire.marca = datos.hardware.marca_aire;
            renderizarVistaAire();

            estadoProy.encendido = Boolean(datos.proyector_encendido);
            if (datos.proyector_fuente) estadoProy.fuente = datos.proyector_fuente;
            estadoProy.congelado = Boolean(datos.proyector_freeze);
            estadoProy.silencio = Boolean(datos.proyector_mute);
            if (datos.hardware?.marca_proyector) estadoProy.marca = datos.hardware.marca_proyector;
            renderizarVistaProyector();

            const avisoPulso = document.getElementById('avisoPulsoProyector');
            if (avisoPulso) {
                avisoPulso.style.display = (datos.comandos_ir_pendientes > 0) ? '' : 'none';
            }
        } catch (err) {
            const pildora = document.getElementById('insigniaConexion');
            const txtCon = document.getElementById('textoConexion');
            if (pildora && txtCon) {
                pildora.className = 'pildora-enlace sin-conexion';
                txtCon.textContent = 'Sin señal';
            }
        }
    }

    // Accion 1: Iluminacion (1 toque)
    async function cambiarLuces(nuevoEstado) {
        const previo = estadoLucesActual;
        estadoLucesActual = nuevoEstado ? 1 : 0;
        renderizarVistaLuces();
        parpadearLedRemoto();
        emitirTono(estadoLucesActual ? 880 : 620, 45);

        try {
            const datos = await peticionJson('api/luces.php', {
                method: 'POST',
                body: JSON.stringify({ aula_id: aulaActualId, estado: estadoLucesActual, csrf_token: tokenCsrf })
            });
            if (!datos.ok) throw new Error(datos.error || 'Error en luces');
            mostrarAviso(estadoLucesActual ? 'Iluminación encendida' : 'Iluminación apagada');
        } catch (e) {
            estadoLucesActual = previo;
            renderizarVistaLuces();
            mostrarAviso('No se pudo accionar la iluminación', 'error');
        }
    }

    document.getElementById('interruptorLuces')?.addEventListener('click', () => cambiarLuces(estadoLucesActual ? 0 : 1));
    document.getElementById('botonSuperficieLuces')?.addEventListener('click', () => cambiarLuces(estadoLucesActual ? 0 : 1));
    document.getElementById('botonLucesEncender')?.addEventListener('click', () => cambiarLuces(1));
    document.getElementById('botonLucesApagar')?.addEventListener('click', () => cambiarLuces(0));

    // Accion 2: Climatizacion (Encender / Apagar con 24C fijo por norma escolar)
    async function enviarComandoAire(accion) {
        const previo = estadoAire.encendido;
        estadoAire.encendido = (accion === 'prender');
        estadoAire.temp = 24;
        estadoAire.modo = 'frio';
        estadoAire.fan = 'auto';
        renderizarVistaAire();
        parpadearLedRemoto();
        emitirTono(accion === 'apagar' ? 580 : 840, 40);

        try {
            const datos = await peticionJson('api/aire.php', {
                method: 'POST',
                body: JSON.stringify({
                    aula_id: aulaActualId,
                    accion: accion,
                    encendido: estadoAire.encendido ? 1 : 0,
                    temp: 24,
                    modo: 'frio',
                    fan: 'auto',
                    csrf_token: tokenCsrf
                })
            });
            if (!datos.ok) throw new Error(datos.error);
            mostrarAviso(estadoAire.encendido ? 'Señal de encendido enviada al aire' : 'Señal de apagado enviada al aire');
        } catch (e) {
            estadoAire.encendido = previo;
            renderizarVistaAire();
            mostrarAviso('No se pudo enviar la señal al aire', 'error');
        }
    }

    document.getElementById('botonAireEncender')?.addEventListener('click', () => enviarComandoAire('prender'));
    document.getElementById('botonAireApagar')?.addEventListener('click', () => enviarComandoAire('apagar'));

    // Accion 3: Proyector
    async function enviarComandoProyector(accion, extra = {}) {
        parpadearLedRemoto();
        emitirTono(accion === 'apagar' ? 560 : 850, 45);
        try {
            const datos = await peticionJson('api/proyector.php', {
                method: 'POST',
                body: JSON.stringify(Object.assign({
                    aula_id: aulaActualId,
                    accion: accion,
                    csrf_token: tokenCsrf
                }, extra))
            });
            if (!datos.ok) throw new Error(datos.error);
            if (accion === 'apagar') {
                const avisoPulso = document.getElementById('avisoPulsoProyector');
                if (avisoPulso) {
                    avisoPulso.style.display = '';
                    setTimeout(() => consultarEstado(), 2300);
                }
                mostrarAviso('Señal de apagado enviada al proyector');
            } else if (accion === 'prender') {
                mostrarAviso('Señal de encendido enviada al proyector');
            }
            await consultarEstado();
        } catch (e) {
            mostrarAviso('No se pudo enviar la señal al proyector', 'error');
        }
    }

    async function solicitarApagarProyector() {
        const ok = await pedirConfirmacion({
            titulo: 'Apagar proyector',
            mensaje: '¿Seguro que querés apagar el proyector de este salón?',
            textoConfirmar: 'Apagar',
            peligro: true
        });
        if (!ok) return;
        enviarComandoProyector('apagar');
    }

    document.getElementById('interruptorProyector')?.addEventListener('click', () => {
        if (estadoProy.encendido) solicitarApagarProyector();
        else enviarComandoProyector('prender');
    });
    document.getElementById('botonProyEncender')?.addEventListener('click', () => enviarComandoProyector('prender'));
    document.getElementById('botonProyApagar')?.addEventListener('click', solicitarApagarProyector);
    document.querySelectorAll('[data-proy-fuente]').forEach(btn => {
        btn.addEventListener('click', () => enviarComandoProyector(btn.dataset.proyFuente));
    });
    document.getElementById('botonProyCongelar')?.addEventListener('click', () => enviarComandoProyector('freeze'));
    document.getElementById('botonProySilenciarPantalla')?.addEventListener('click', () => enviarComandoProyector('av_mute'));
    document.getElementById('botonProyVolMenos')?.addEventListener('click', () => enviarComandoProyector('vol_menos'));
    document.getElementById('botonProyVolMas')?.addEventListener('click', () => enviarComandoProyector('vol_mas'));
    document.getElementById('botonProyVolSilencio')?.addEventListener('click', () => enviarComandoProyector('vol_mute'));

    // Escenas rapidas
    async function ejecutarEscenaAula(escena) {
        if (escena === 'cerrar_aula') {
            const ok = await pedirConfirmacion({
                titulo: 'Cerrar aula',
                mensaje: 'Se van a apagar las luces, el aire acondicionado y el proyector de este salón.',
                textoConfirmar: 'Apagar todo',
                peligro: true
            });
            if (!ok) return;
        }
        emitirTono(900, 60);
        try {
            const datos = await peticionJson('api/escenas.php', {
                method: 'POST',
                body: JSON.stringify({
                    aula_id: aulaActualId,
                    escena: escena,
                    aire_temp: 24,
                    aire_modo: 'frio',
                    csrf_token: tokenCsrf
                })
            });
            if (datos.ok) {
                mostrarAviso(datos.mensaje || 'Escena aplicada', 'exito');
                await consultarEstado();
            } else {
                mostrarAviso(datos.error || 'No se pudo aplicar la escena', 'error');
            }
        } catch (e) {
            mostrarAviso('Error de conexión con el módulo', 'error');
        }
    }

    document.querySelectorAll('[data-escena]').forEach(btn => {
        btn.addEventListener('click', () => ejecutarEscenaAula(btn.dataset.escena));
    });

    // ------------------------------------------------------------------------
    // 6. PERFIL PERSONAL Y SEGURIDAD (#vista-ajustes)
    // ------------------------------------------------------------------------
    document.getElementById('formularioPerfilNombre')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const nombre = document.getElementById('campoPerfilNombre')?.value.trim() || '';
        if (nombre.length < 2) return;
        try {
            const d = await peticionJson('api/perfil.php', {
                method: 'POST',
                body: JSON.stringify({ operacion: 'actualizar_perfil', nombre_completo: nombre, csrf_token: tokenCsrf })
            });
            if (d.ok) {
                document.querySelectorAll('.texto-usuario-sesion').forEach(el => { el.textContent = nombre; });
                mostrarAviso('Nombre actualizado', 'exito');
            } else {
                mostrarAviso(d.error || 'No se pudo actualizar', 'error');
            }
        } catch (err) {
            mostrarAviso('Error al guardar el perfil', 'error');
        }
    });

    document.getElementById('formularioPerfilClave')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const actual = document.getElementById('campoClaveActual')?.value || '';
        const nueva = document.getElementById('campoClaveNueva')?.value || '';
        const confirmar = document.getElementById('campoClaveConfirmar')?.value || '';
        if (nueva !== confirmar) {
            mostrarAviso('Las contraseñas nuevas no coinciden', 'error');
            return;
        }
        try {
            const d = await peticionJson('api/perfil.php', {
                method: 'POST',
                body: JSON.stringify({
                    operacion: 'cambiar_password',
                    password_actual: actual,
                    password_nueva: nueva,
                    password_confirmar: confirmar,
                    csrf_token: tokenCsrf
                })
            });
            if (d.ok) {
                e.target.reset();
                mostrarAviso('Contraseña actualizada correctamente', 'exito');
            } else {
                mostrarAviso(d.error || 'Contraseña actual incorrecta', 'error');
            }
        } catch (err) {
            mostrarAviso('Error de conexión', 'error');
        }
    });

    // ------------------------------------------------------------------------
    // 7. GESTION DE ESPACIOS Y CATEGORIAS (ADMIN)
    // ------------------------------------------------------------------------
    async function cargarAulas() {
        try {
            const datos = await peticionJson('api/aulas.php');
            if (!datos.ok || !Array.isArray(datos.aulas)) return;
            cacheAulas = datos.aulas;

            // Selector superior de aula activa (Admin)
            const selCab = document.getElementById('selectorAulaCabecera');
            if (selCab) {
                selCab.innerHTML = '';
                cacheAulas.forEach(a => {
                    const opt = document.createElement('option');
                    opt.value = String(a.id);
                    opt.textContent = a.nombre + (a.activa ? '' : ' (Suspendido)');
                    if (a.id === aulaActualId) opt.selected = true;
                    selCab.appendChild(opt);
                });
            }

            // Filtro de aulas en Registro de Actividad
            const selReg = document.getElementById('filtroRegistroAula');
            if (selReg) {
                const valorPrevio = selReg.value;
                selReg.innerHTML = '<option value="">Todos los espacios</option>';
                cacheAulas.forEach(a => {
                    const opt = document.createElement('option');
                    opt.value = String(a.id);
                    opt.textContent = a.nombre;
                    selReg.appendChild(opt);
                });
                selReg.value = valorPrevio;
            }

            const aulaActivaObj = cacheAulas.find(a => a.id === aulaActualId) || cacheAulas[0];
            const titSalon = document.getElementById('tituloSalonActivo');
            if (titSalon && aulaActivaObj) titSalon.textContent = aulaActivaObj.nombre;

            if (esAdmin) {
                renderizarResumenYTableroEspacios();
                sincronizarBarraAsignacionIr();
            }
        } catch (e) {}
    }

    document.getElementById('selectorAulaCabecera')?.addEventListener('change', (e) => {
        aulaActualId = parseInt(e.target.value, 10) || 1;
        const aulaObj = cacheAulas.find(a => a.id === aulaActualId);
        const titSalon = document.getElementById('tituloSalonActivo');
        if (titSalon && aulaObj) titSalon.textContent = aulaObj.nombre;
        consultarEstado();
        sincronizarBarraAsignacionIr();
        renderizarResumenYTableroEspacios();
    });

    function renderizarResumenYTableroEspacios() {
        const cont = document.getElementById('grillaTableroAulas');
        if (!cont) return;

        let lucesOn = 0, airesOn = 0, proyOn = 0;
        cacheAulas.forEach(a => {
            if (a.estado?.luces) lucesOn++;
            if (a.estado?.aire_encendido) airesOn++;
            if (a.estado?.proyector_encendido) proyOn++;
        });

        const resumenTxt = document.getElementById('resumenTextoEscuela');
        if (resumenTxt) {
            const total = cacheAulas.length;
            resumenTxt.textContent = `${total} ${total === 1 ? 'salón' : 'salones'} · ${lucesOn} con luz · ${airesOn} con aire · ${proyOn} con proyector`;
        }

        const textoBuscar = (document.getElementById('filtroTableroTexto')?.value || '').trim().toLowerCase();
        const estFiltro = document.getElementById('filtroTableroEstado')?.value || filtroEstadoEspacios;

        const filtradas = cacheAulas.filter(a => {
            if (textoBuscar && !a.nombre.toLowerCase().includes(textoBuscar)) return false;
            if (estFiltro === 'encendidos' && !(a.estado?.luces || a.estado?.aire_encendido || a.estado?.proyector_encendido)) return false;
            return true;
        });

        if (filtradas.length === 0) {
            cont.innerHTML = '<div class="estado-vacio" style="grid-column:1/-1;">No hay salones que coincidan con la búsqueda.</div>';
            return;
        }

        cont.innerHTML = '';
        filtradas.forEach(a => {
            const card = document.createElement('article');
            card.className = 'tarjeta-espacio-item'
                + (a.id === aulaActualId ? ' seleccionada' : '')
                + (!a.activa ? ' suspendida' : '');

            const badgeEstado = !a.activa
                ? '<span class="pildora-enlace sin-conexion">Suspendido</span>'
                : (a.id === aulaActualId
                    ? '<span class="pildora-enlace en-linea"><span class="punto-enlace"></span>Seleccionado</span>'
                    : '');

            const luzOn = Boolean(a.estado?.luces);
            const aireOn = Boolean(a.estado?.aire_encendido);
            const proyEnc = Boolean(a.estado?.proyector_encendido);

            card.innerHTML = `
                <div class="espacio-fila-top">
                    <div>
                        <h3 class="espacio-nombre">${escaparHtml(a.nombre)}</h3>
                        <div class="espacio-meta">${escaparHtml(a.tipo)} · Usuario: <strong>${escaparHtml(a.usuario_acceso || a.nombre)}</strong></div>
                    </div>
                    ${badgeEstado}
                </div>
                <div class="espacio-pildoras-estado">
                    <span class="pildora-mini ${luzOn ? 'activa-luz' : ''}">Luz: ${luzOn ? 'Encendida' : 'Apagada'}</span>
                    <span class="pildora-mini ${aireOn ? 'activa-aire' : ''}">Aire: ${aireOn ? 'Encendido' : 'Apagado'}</span>
                    <span class="pildora-mini ${proyEnc ? 'activa-proy' : ''}">Proyector: ${proyEnc ? 'Encendido' : 'Apagado'}</span>
                </div>
                <div class="espacio-acciones">
                    <button type="button" class="boton boton-primario boton-chico btn-operar-espacio">Entrar al aula</button>
                    <button type="button" class="boton boton-sutil boton-chico btn-apagar-espacio">Apagar todo</button>
                    <button type="button" class="boton boton-sutil boton-chico btn-editar-espacio">Editar</button>
                </div>
            `;

            const entrarAlSalon = () => {
                aulaActualId = a.id;
                const selCab = document.getElementById('selectorAulaCabecera');
                if (selCab) selCab.value = String(a.id);
                const titSalon = document.getElementById('tituloSalonActivo');
                if (titSalon) titSalon.textContent = a.nombre;
                consultarEstado();
                cambiarVista('vista-aula');
            };

            card.addEventListener('click', (e) => {
                if (e.target.closest('button')) return;
                entrarAlSalon();
            });

            card.querySelector('.btn-operar-espacio')?.addEventListener('click', (e) => {
                e.stopPropagation();
                entrarAlSalon();
            });

            card.querySelector('.btn-apagar-espacio')?.addEventListener('click', async (e) => {
                e.stopPropagation();
                const ok = await pedirConfirmacion({
                    titulo: `Apagar ${a.nombre}`,
                    mensaje: 'Se van a apagar las luces, el aire acondicionado y el proyector de este salón.',
                    textoConfirmar: 'Apagar todo',
                    peligro: true
                });
                if (!ok) return;
                await peticionJson('api/aulas.php', {
                    method: 'POST',
                    body: JSON.stringify({ operacion: 'apagar_todo', aula_id: a.id, csrf_token: tokenCsrf })
                });
                mostrarAviso(`Equipos apagados en ${a.nombre}`, 'exito');
                cargarAulas();
                if (a.id === aulaActualId) consultarEstado();
            });

            card.querySelector('.btn-editar-espacio')?.addEventListener('click', (e) => {
                e.stopPropagation();
                abrirEditorEspacio(a);
            });

            cont.appendChild(card);
        });
    }

    document.getElementById('filtroTableroTexto')?.addEventListener('input', renderizarResumenYTableroEspacios);
    document.getElementById('filtroTableroEstado')?.addEventListener('change', (e) => {
        filtroEstadoEspacios = e.target.value;
        renderizarResumenYTableroEspacios();
    });

    document.getElementById('botonAbrirApagadoSelectivo')?.addEventListener('click', () => abrirModal('modalApagadoSelectivo'));

    // Apagado global selectivo o total
    document.querySelectorAll('.boton-apagar-servicio').forEach(btn => {
        btn.addEventListener('click', async () => {
            const srv = btn.dataset.servicio;
            const nombresSrv = { luces: 'todas las luces', aire: 'todos los aires acondicionados', proyector: 'todos los proyectores' };
            const ok = await pedirConfirmacion({
                titulo: 'Apagado general',
                mensaje: `¿Seguro que querés apagar ${nombresSrv[srv] || srv} en toda la escuela?`,
                textoConfirmar: 'Apagar',
                peligro: true
            });
            if (!ok) return;
            const d = await peticionJson('api/aulas.php', {
                method: 'POST',
                body: JSON.stringify({ operacion: 'apagar_servicio', servicio: srv, csrf_token: tokenCsrf })
            });
            cerrarModal('modalApagadoSelectivo');
            if (d.ok) {
                mostrarAviso(d.mensaje, 'exito');
                cargarAulas();
                consultarEstado();
            }
        });
    });

    document.getElementById('botonApagarTodasAulas')?.addEventListener('click', async () => {
        const ok = await pedirConfirmacion({
            titulo: 'Apagar toda la escuela',
            mensaje: 'Se van a apagar todos los equipos en todos los salones activos.',
            textoConfirmar: 'Apagar todo',
            peligro: true
        });
        if (!ok) return;
        const d = await peticionJson('api/aulas.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'apagar_todo', aula_id: 'todas', csrf_token: tokenCsrf })
        });
        if (d.ok) {
            mostrarAviso(d.mensaje, 'exito');
            cargarAulas();
            consultarEstado();
        }
    });

    function poblarSelectoresPerfilesEnModalEspacio(idAire = 1, idProy = 2) {
        const selAire = document.getElementById('aulaPerfilAire');
        const selProy = document.getElementById('aulaPerfilProy');
        const aires = cachePerfilesIr.filter(p => p.categoria === 'aire');
        const proys = cachePerfilesIr.filter(p => p.categoria === 'proyector');

        if (selAire) {
            selAire.innerHTML = aires.map(p => `<option value="${p.id}">${escaparHtml(p.nombre)}</option>`).join('');
            selAire.value = String(idAire);
        }
        if (selProy) {
            selProy.innerHTML = proys.map(p => `<option value="${p.id}">${escaparHtml(p.nombre)}</option>`).join('');
            selProy.value = String(idProy);
        }
    }

    let aulaEditandoActual = null;

    function abrirEditorEspacio(aula = null) {
        aulaEditandoActual = aula;
        document.getElementById('campoAulaId').value = aula ? String(aula.id) : '0';
        document.getElementById('aulaNombre').value = aula ? aula.nombre : '';
        const selTipo = document.getElementById('aulaTipo');
        if (selTipo && aula) selTipo.value = aula.tipo;
        const campoClave = document.getElementById('aulaClave');
        if (campoClave) {
            campoClave.value = '';
            campoClave.placeholder = aula ? 'Dejar vacío para conservar actual' : 'Vacío usa aula123';
        }
        document.getElementById('tituloFormularioAula').textContent = aula ? `Editar: ${aula.nombre}` : 'Agregar espacio';
        document.getElementById('textoBotonGuardarAula').textContent = aula ? 'Guardar cambios' : 'Crear espacio';
        poblarSelectoresPerfilesEnModalEspacio(
            aula?.hardware?.perfil_aire_id || 1,
            aula?.hardware?.perfil_proyector_id || 2
        );

        const bloqueSec = document.getElementById('accionesSecundariasEspacio');
        const btnToggle = document.getElementById('botonToggleEspacioModal');
        const btnBorrar = document.getElementById('botonEliminarEspacioModal');
        if (bloqueSec) {
            bloqueSec.style.display = aula ? 'flex' : 'none';
        }
        if (btnToggle && aula) {
            btnToggle.textContent = aula.activa ? 'Suspender salón' : 'Reactivar salón';
        }
        if (btnBorrar) {
            btnBorrar.style.display = (aula && aula.id > 1) ? '' : 'none';
        }
        abrirModal('modalEspacio');
    }

    document.getElementById('botonToggleEspacioModal')?.addEventListener('click', async () => {
        if (!aulaEditandoActual) return;
        const d = await peticionJson('api/aulas.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'toggle_activa', id: aulaEditandoActual.id, csrf_token: tokenCsrf })
        });
        if (d.ok) {
            cerrarModal('modalEspacio');
            mostrarAviso(d.mensaje || 'Estado del salón actualizado', 'exito');
            cargarAulas();
        }
    });

    document.getElementById('botonEliminarEspacioModal')?.addEventListener('click', async () => {
        if (!aulaEditandoActual || aulaEditandoActual.id <= 1) return;
        const ok = await pedirConfirmacion({
            titulo: 'Eliminar salón',
            mensaje: `¿Eliminar definitivamente "${aulaEditandoActual.nombre}" y su cuenta de acceso?`,
            textoConfirmar: 'Eliminar',
            peligro: true
        });
        if (!ok) return;
        const d = await peticionJson('api/aulas.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'eliminar', id: aulaEditandoActual.id, csrf_token: tokenCsrf })
        });
        if (d.ok) {
            if (aulaActualId === aulaEditandoActual.id) aulaActualId = 1;
            cerrarModal('modalEspacio');
            mostrarAviso('Espacio eliminado', 'exito');
            cargarAulas();
        } else {
            mostrarAviso(d.error || 'No se pudo eliminar', 'error');
        }
    });

    document.getElementById('botonNuevoEspacio')?.addEventListener('click', () => abrirEditorEspacio(null));

    document.getElementById('formularioAula')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const id = parseInt(document.getElementById('campoAulaId').value || '0', 10);
        const cuerpo = {
            operacion: id > 0 ? 'editar' : 'crear',
            id: id,
            nombre: document.getElementById('aulaNombre').value.trim(),
            tipo: document.getElementById('aulaTipo').value,
            password: document.getElementById('aulaClave').value,
            perfil_aire_id: parseInt(document.getElementById('aulaPerfilAire')?.value || '1', 10),
            perfil_proyector_id: parseInt(document.getElementById('aulaPerfilProy')?.value || '2', 10),
            csrf_token: tokenCsrf
        };
        const d = await peticionJson('api/aulas.php', { method: 'POST', body: JSON.stringify(cuerpo) });
        if (d.ok) {
            cerrarModal('modalEspacio');
            mostrarAviso(d.mensaje || 'Espacio guardado', 'exito');
            await cargarAulas();
            consultarEstado();
        } else {
            mostrarAviso(d.error || 'No se pudo guardar el espacio', 'error');
        }
    });

    // Categorias de espacio
    async function cargarTiposEspacio() {
        if (!esAdmin) return;
        try {
            const d = await peticionJson('api/tipos_espacio.php');
            if (!d.ok || !Array.isArray(d.tipos)) return;
            cacheTipos = d.tipos;

            const selTipoAula = document.getElementById('aulaTipo');
            const selFiltroTipo = document.getElementById('filtroTableroTipo');
            if (selTipoAula) {
                selTipoAula.innerHTML = cacheTipos.map(t => `<option value="${escaparHtml(t.nombre)}">${escaparHtml(t.nombre)}</option>`).join('');
            }
            if (selFiltroTipo) {
                const act = selFiltroTipo.value;
                selFiltroTipo.innerHTML = '<option value="">Todas las categorías</option>'
                    + cacheTipos.map(t => `<option value="${escaparHtml(t.nombre)}">${escaparHtml(t.nombre)}</option>`).join('');
                selFiltroTipo.value = act;
            }

            const lista = document.getElementById('listaTiposEspacio');
            if (lista) {
                lista.innerHTML = '';
                cacheTipos.forEach(t => {
                    const chip = document.createElement('span');
                    chip.className = 'chip-categoria';
                    chip.innerHTML = `<i class="icono ${escaparHtml(t.icono || 'ico-puerta')}"></i><span>${escaparHtml(t.nombre)}</span>`;
                    if (t.nombre !== 'Aula') {
                        const btnX = document.createElement('button');
                        btnX.type = 'button';
                        btnX.textContent = '×';
                        btnX.title = 'Eliminar categoría';
                        btnX.addEventListener('click', async () => {
                            const r = await peticionJson('api/tipos_espacio.php', {
                                method: 'POST',
                                body: JSON.stringify({ operacion: 'eliminar', id: t.id, csrf_token: tokenCsrf })
                            });
                            if (r.ok) cargarTiposEspacio();
                            else mostrarAviso(r.error || 'En uso por un espacio', 'error');
                        });
                        chip.appendChild(btnX);
                    }
                    lista.appendChild(chip);
                });
            }
        } catch (e) {}
    }

    document.getElementById('botonAbrirModalTipos')?.addEventListener('click', () => {
        cargarTiposEspacio();
        abrirModal('modalTipos');
    });

    document.getElementById('formularioTipoEspacio')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const nombre = document.getElementById('nuevoTipoNombre').value.trim();
        const icono = document.getElementById('nuevoTipoIcono').value;
        const d = await peticionJson('api/tipos_espacio.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'crear', nombre, icono, csrf_token: tokenCsrf })
        });
        if (d.ok) {
            document.getElementById('nuevoTipoNombre').value = '';
            mostrarAviso('Categoría agregada', 'exito');
            cargarTiposEspacio();
        } else {
            mostrarAviso(d.error || 'No se pudo crear', 'error');
        }
    });

    // ------------------------------------------------------------------------
    // 8. PERFILES Y CLONADOR DE CODIGOS INFRARROJOS (#vista-infrarrojo)
    // ------------------------------------------------------------------------
    function sincronizarBarraAsignacionIr() {
        const aulaObj = cacheAulas.find(a => a.id === aulaActualId) || cacheAulas[0];
        if (!aulaObj) return;
        const lbl = document.getElementById('nombreAulaAsignacionIr');
        if (lbl) lbl.textContent = aulaObj.nombre;

        const selAire = document.getElementById('selectorAsignarAireIr');
        const selProy = document.getElementById('selectorAsignarProyIr');
        const aires = cachePerfilesIr.filter(p => p.categoria === 'aire');
        const proys = cachePerfilesIr.filter(p => p.categoria === 'proyector');

        if (selAire && aires.length) {
            selAire.innerHTML = aires.map(p => `<option value="${p.id}">${escaparHtml(p.nombre)}</option>`).join('');
            selAire.value = String(aulaObj.hardware?.perfil_aire_id || 1);
        }
        if (selProy && proys.length) {
            selProy.innerHTML = proys.map(p => `<option value="${p.id}">${escaparHtml(p.nombre)}</option>`).join('');
            selProy.value = String(aulaObj.hardware?.perfil_proyector_id || 2);
        }
    }

    async function cargarPerfilesIr() {
        if (!esAdmin) return;
        try {
            const d = await peticionJson('api/perfiles_ir.php');
            if (!d.ok) return;
            cachePerfilesIr = d.perfiles || [];
            cacheCapturasIr = d.capturas || [];
            if (cacheCapturasIr.length > 0) {
                ultimoIdCapturaConocido = Math.max(...cacheCapturasIr.map(c => c.id));
            }
            renderizarCatalogoPerfilesIr();
            renderizarMonitorCapturasIr();
            sincronizarBarraAsignacionIr();
        } catch (e) {}
    }

    function renderizarCatalogoPerfilesIr() {
        const contAire = document.getElementById('listaPerfilesAire');
        const contProy = document.getElementById('listaPerfilesProy');
        if (!contAire || !contProy) return;

        const dibujarGrupo = (contenedor, items) => {
            contenedor.innerHTML = '';
            items.forEach(p => {
                const esProtegido = (p.id === 1 || p.id === 2);
                const modoDetalle = esProtegido
                    ? 'Incluido de fábrica'
                    : 'Agregado manualmente';

                const fila = document.createElement('div');
                fila.className = 'item-lista-admin';
                fila.innerHTML = `
                    <div class="item-lista-info">
                        <strong>${escaparHtml(p.nombre)}</strong>
                        <span>${escaparHtml(modoDetalle)}</span>
                    </div>
                    <div class="caja-flex separacion-1">
                        <button type="button" class="boton boton-sutil boton-chico btn-editar-ir">Ver / Copiar botones</button>
                        ${!esProtegido ? '<button type="button" class="boton boton-sutil boton-chico texto-peligro btn-borrar-ir">Eliminar</button>' : ''}
                    </div>
                `;
                fila.querySelector('.btn-editar-ir')?.addEventListener('click', () => abrirModalEditorIr(p));
                fila.querySelector('.btn-borrar-ir')?.addEventListener('click', async () => {
                    const ok = await pedirConfirmacion({
                        titulo: 'Eliminar marca',
                        mensaje: `¿Seguro que querés eliminar la marca "${p.nombre}"?`,
                        textoConfirmar: 'Eliminar',
                        peligro: true
                    });
                    if (!ok) return;
                    const r = await peticionJson('api/perfiles_ir.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'eliminar', id: p.id, csrf_token: tokenCsrf })
                    });
                    if (r.ok) {
                        mostrarAviso('Marca eliminada');
                        cargarPerfilesIr();
                        cargarAulas();
                    } else {
                        mostrarAviso(r.error || 'No se pudo eliminar', 'error');
                    }
                });
                contenedor.appendChild(fila);
            });
        };

        dibujarGrupo(contAire, cachePerfilesIr.filter(p => p.categoria === 'aire'));
        dibujarGrupo(contProy, cachePerfilesIr.filter(p => p.categoria === 'proyector'));
    }

    function renderizarMonitorCapturasIr() {
        const cont = document.getElementById('listaCapturasRecientesIr');
        if (!cont) return;
        if (!cacheCapturasIr.length) {
            cont.innerHTML = '<div class="estado-vacio-chico">Todavía no se recibió ninguna señal. Apuntá un control remoto a la caja del aula y apretá un botón.</div>';
            return;
        }
        cont.innerHTML = '';
        cacheCapturasIr.slice(0, 8).forEach(c => {
            const div = document.createElement('div');
            div.className = 'fila-captura-ir';
            div.innerHTML = `
                <div>
                    <strong class="codigo-mono">${escaparHtml(c.valor)}</strong>
                    <span class="texto-secundario"> · ${escaparHtml(String(c.creado_en || '').slice(11, 19))}</span>
                </div>
                <div class="caja-flex separacion-1">
                    <button type="button" class="boton boton-sutil boton-chico btn-probar-cap">Probar</button>
                    <button type="button" class="boton boton-primario boton-chico btn-usar-cap">Guardar como marca nueva</button>
                </div>
            `;
            div.querySelector('.btn-probar-cap')?.addEventListener('click', async () => {
                const r = await peticionJson('api/perfiles_ir.php', {
                    method: 'POST',
                    body: JSON.stringify({ operacion: 'probar_codigo', protocolo: c.protocolo, codigo_hex: c.valor, bits: c.bits, csrf_token: tokenCsrf })
                });
                mostrarAviso(r.mensaje || 'Señal emitida', r.ok ? 'exito' : 'error');
            });
            div.querySelector('.btn-usar-cap')?.addEventListener('click', () => {
                abrirModalEditorIr({
                    id: 0,
                    nombre: '',
                    categoria: 'aire',
                    protocolo: c.protocolo,
                    bits: c.bits || 32,
                    hex_prender: c.valor
                });
            });
            cont.appendChild(div);
        });
    }

    document.getElementById('botonGuardarAsignacionIr')?.addEventListener('click', async () => {
        const idAire = parseInt(document.getElementById('selectorAsignarAireIr')?.value || '1', 10);
        const idProy = parseInt(document.getElementById('selectorAsignarProyIr')?.value || '2', 10);
        const r = await peticionJson('api/perfiles_ir.php', {
            method: 'POST',
            body: JSON.stringify({
                operacion: 'asignar_aula',
                aula_id: aulaActualId,
                perfil_aire_id: idAire,
                perfil_proyector_id: idProy,
                csrf_token: tokenCsrf
            })
        });
        if (r.ok) {
            mostrarAviso(r.mensaje || 'Marcas asignadas al espacio', 'exito');
            await cargarAulas();
            consultarEstado();
        } else {
            mostrarAviso(r.error || 'Error al asignar', 'error');
        }
    });

    document.getElementById('botonRefrescarCapturasIr')?.addEventListener('click', cargarPerfilesIr);
    document.getElementById('botonLimpiarCapturasIr')?.addEventListener('click', async () => {
        await peticionJson('api/perfiles_ir.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'limpiar_capturas', csrf_token: tokenCsrf })
        });
        cargarPerfilesIr();
    });

    function adaptarCamposModalIr() {
        const cat = document.getElementById('irCategoria')?.value || 'aire';
        const esProy = (cat === 'proyector');

        document.querySelectorAll('.opcion-tipo-equipo').forEach(btn => {
            const activo = (btn.dataset.catIr === cat);
            btn.classList.toggle('activo', activo);
            btn.setAttribute('aria-pressed', activo ? 'true' : 'false');
        });
        document.querySelectorAll('.fila-solo-proy').forEach(el => { el.style.display = esProy ? '' : 'none'; });
        const optDoble = document.getElementById('opcionDoblePulso');
        if (optDoble) optDoble.style.display = esProy ? '' : 'none';
    }

    document.querySelectorAll('.opcion-tipo-equipo').forEach(btn => {
        btn.addEventListener('click', () => {
            const inp = document.getElementById('irCategoria');
            if (inp) inp.value = btn.dataset.catIr || 'aire';
            adaptarCamposModalIr();
        });
    });
    document.getElementById('irProtocolo')?.addEventListener('change', () => {
        const proto = document.getElementById('irProtocolo').value;
        const inpBits = document.getElementById('irBits');
        if (proto === 'COOLIX') inpBits.value = '24';
        else if (proto === 'SONY') inpBits.value = '20';
        else if (proto === 'MIDEA' || proto === 'PANASONIC') inpBits.value = '48';
        else inpBits.value = '32';
        adaptarCamposModalIr();
    });

    function abrirModalEditorIr(p = null) {
        detenerEscuchaIr();
        document.getElementById('irPerfilId').value = p && p.id ? String(p.id) : '0';
        document.getElementById('irNombre').value = p?.nombre || '';
        document.getElementById('irCategoria').value = p?.categoria || 'aire';

        const selProto = document.getElementById('irProtocolo');
        const protoBuscado = (p?.protocolo || 'NEC').toUpperCase();
        if ([...selProto.options].some(o => o.value === protoBuscado)) {
            selProto.value = protoBuscado;
        } else {
            selProto.value = 'NEC';
        }

        document.getElementById('irBits').value = String(p?.bits || 32);
        document.getElementById('irNativoCoolix').checked = Boolean(p?.nativo_coolix);
        document.getElementById('irDoblePulso').checked = p ? Boolean(p.doble_pulso) : true;
        document.getElementById('irHexPreambulo').value = p?.hex_preambulo || '';
        document.getElementById('irHexPrender').value = p?.hex_prender || '';
        document.getElementById('irHexApagar').value = p?.hex_apagar || '';
        document.getElementById('irHexExtra1').value = p?.hex_extra1 || '';
        document.getElementById('irHexExtra2').value = p?.hex_extra2 || '';
        document.getElementById('irHexExtra3').value = p?.hex_extra3 || '';
        document.getElementById('irHexExtra4').value = p?.hex_extra4 || '';
        document.getElementById('irHexExtra5').value = p?.hex_extra5 || '';
        document.getElementById('irHexVolMas').value = p?.hex_vol_mas || '';
        document.getElementById('irHexVolMenos').value = p?.hex_vol_menos || '';

        document.getElementById('tituloModalPerfilIr').textContent = (p && p.id)
            ? `Botones de ${p.nombre}`
            : 'Agregar marca de equipo';

        adaptarCamposModalIr();
        abrirModal('modalPerfilIr');
    }

    document.getElementById('botonNuevoPerfilIr')?.addEventListener('click', () => abrirModalEditorIr(null));

    // Escucha en vivo del receptor KY-022 para autocompletar cualquier boton
    function detenerEscuchaIr() {
        if (temporizadorEscuchaIr) {
            clearInterval(temporizadorEscuchaIr);
            temporizadorEscuchaIr = null;
        }
        campoDestinoEscuchaIr = null;
        const banner = document.getElementById('bannerEscuchaIr');
        if (banner) banner.style.display = 'none';
    }

    document.getElementById('botonCancelarEscuchaIr')?.addEventListener('click', detenerEscuchaIr);

    document.querySelectorAll('.btn-capturar-ir').forEach(btn => {
        btn.addEventListener('click', async () => {
            detenerEscuchaIr();
            campoDestinoEscuchaIr = document.getElementById(btn.dataset.campo);
            if (!campoDestinoEscuchaIr) return;

            // Tomar el ID mas reciente actual como linea de base
            try {
                const base = await peticionJson('api/perfiles_ir.php');
                if (base.ok && Array.isArray(base.capturas) && base.capturas.length > 0) {
                    ultimoIdCapturaConocido = Math.max(...base.capturas.map(c => c.id));
                }
            } catch (e) {}

            const banner = document.getElementById('bannerEscuchaIr');
            if (banner) banner.style.display = 'flex';
            let intentos = 0;

            temporizadorEscuchaIr = setInterval(async () => {
                intentos++;
                if (intentos > 24) {
                    detenerEscuchaIr();
                    mostrarAviso('Tiempo de escucha agotado. Intentá de nuevo acercando el control remoto.', 'error');
                    return;
                }
                try {
                    const d = await peticionJson('api/perfiles_ir.php');
                    if (d.ok && Array.isArray(d.capturas) && d.capturas.length > 0) {
                        const masNueva = d.capturas[0];
                        if (masNueva.id > ultimoIdCapturaConocido) {
                            ultimoIdCapturaConocido = masNueva.id;
                            if (campoDestinoEscuchaIr) {
                                campoDestinoEscuchaIr.value = masNueva.valor;
                            }
                            const selProto = document.getElementById('irProtocolo');
                            const protoCap = String(masNueva.protocolo || '').toUpperCase();
                            if (selProto && [...selProto.options].some(o => o.value === protoCap)) {
                                selProto.value = protoCap;
                            }
                            if (masNueva.bits > 0) {
                                document.getElementById('irBits').value = String(masNueva.bits);
                            }
                            adaptarCamposModalIr();
                            emitirTono(1040, 80);
                            mostrarAviso(`Código capturado: ${masNueva.valor} (${masNueva.protocolo})`, 'exito');
                            detenerEscuchaIr();
                        }
                    }
                } catch (e) {}
            }, 550);
        });
    });

    // Probar un codigo individual en vivo sobre GPIO 18
    document.querySelectorAll('.btn-probar-ir').forEach(btn => {
        btn.addEventListener('click', async () => {
            const inp = document.getElementById(btn.dataset.campo);
            const hex = inp?.value.trim() || '';
            if (!hex) {
                mostrarAviso('Escribí o capturá primero un código hexadecimal', 'error');
                return;
            }
            const proto = document.getElementById('irProtocolo').value;
            const bits = parseInt(document.getElementById('irBits').value || '32', 10);
            const pre = document.getElementById('irHexPreambulo').value.trim();

            emitirTono(860, 40);
            const r = await peticionJson('api/perfiles_ir.php', {
                method: 'POST',
                body: JSON.stringify({
                    operacion: 'probar_codigo',
                    protocolo: proto,
                    codigo_hex: hex,
                    preambulo_hex: pre,
                    bits: bits,
                    csrf_token: tokenCsrf
                })
            });
            mostrarAviso(r.ok ? r.mensaje : (r.error || 'Código inválido'), r.ok ? 'exito' : 'error');
        });
    });

    document.getElementById('formularioPerfilIr')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const id = parseInt(document.getElementById('irPerfilId').value || '0', 10);
        const payload = {
            operacion: id > 0 ? 'editar' : 'crear',
            id: id,
            nombre: document.getElementById('irNombre').value.trim(),
            categoria: document.getElementById('irCategoria').value,
            protocolo: document.getElementById('irProtocolo').value,
            bits: parseInt(document.getElementById('irBits').value || '32', 10),
            nativo_coolix: document.getElementById('irNativoCoolix').checked ? 1 : 0,
            doble_pulso: document.getElementById('irDoblePulso').checked ? 1 : 0,
            hex_preambulo: document.getElementById('irHexPreambulo').value.trim(),
            hex_prender: document.getElementById('irHexPrender').value.trim(),
            hex_apagar: document.getElementById('irHexApagar').value.trim(),
            hex_extra1: document.getElementById('irHexExtra1').value.trim(),
            hex_extra2: document.getElementById('irHexExtra2').value.trim(),
            hex_extra3: document.getElementById('irHexExtra3').value.trim(),
            hex_extra4: document.getElementById('irHexExtra4').value.trim(),
            hex_extra5: document.getElementById('irHexExtra5').value.trim(),
            hex_vol_mas: document.getElementById('irHexVolMas').value.trim(),
            hex_vol_menos: document.getElementById('irHexVolMenos').value.trim(),
            csrf_token: tokenCsrf
        };

        const d = await peticionJson('api/perfiles_ir.php', { method: 'POST', body: JSON.stringify(payload) });
        if (d.ok) {
            cerrarModal('modalPerfilIr');
            mostrarAviso(d.mensaje || 'Perfil infrarrojo guardado', 'exito');
            await cargarPerfilesIr();
            await cargarAulas();
            consultarEstado();
        } else {
            mostrarAviso(d.error || 'No se pudo guardar el perfil', 'error');
        }
    });

    // ------------------------------------------------------------------------
    // 9. HORARIOS AUTOMATICOS, REGISTRO CSV, ADMINS Y RED WI-FI
    // ------------------------------------------------------------------------
    async function cargarHorarios() {
        if (!esAdmin) return;
        const cont = document.getElementById('listaTarjetasHorarios');
        if (!cont) return;
        try {
            const d = await peticionJson('api/horarios.php');
            if (!d.ok) return;
            if (d.hora_servidor) {
                const s = String(d.hora_servidor);
                const hhmm = s.length >= 16 ? s.slice(11, 16) : s.slice(0, 5);
                const rel = document.querySelector('#insigniaHoraServidor span');
                if (rel) rel.textContent = 'Hora: ' + hhmm;
            }
            const lista = d.horarios || [];
            if (!lista.length) {
                cont.innerHTML = '<div class="estado-vacio">No hay reglas programadas. Creá una con el botón "Nueva regla".</div>';
                return;
            }
            const mapaAcc = { todo: 'Apagar todo', luces: 'Solo luces', aire: 'Solo aires', proyector: 'Solo proyectores' };
            cont.innerHTML = '';
            lista.forEach(h => {
                const item = document.createElement('div');
                item.className = 'item-lista-admin ficha-equipo';
                item.innerHTML = `
                    <div class="item-lista-info">
                        <strong>${escaparHtml(h.hora)} hs · ${escaparHtml(h.nombre)}</strong>
                        <span>${escaparHtml(mapaAcc[h.accion] || h.accion)} · Días: ${escaparHtml(h.dias)} · ${h.activo ? 'Activa' : 'Pausada'}</span>
                    </div>
                    <div class="caja-flex separacion-1">
                        <button type="button" class="boton boton-sutil boton-chico btn-probar-hor">Ejecutar ahora</button>
                        <button type="button" class="boton boton-sutil boton-chico btn-toggle-hor">${h.activo ? 'Pausar' : 'Activar'}</button>
                        <button type="button" class="boton boton-sutil boton-chico texto-peligro btn-borrar-hor">Eliminar</button>
                    </div>
                `;
                item.querySelector('.btn-probar-hor')?.addEventListener('click', async () => {
                    const r = await peticionJson('api/horarios.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'ejecutar_ahora', id: h.id, csrf_token: tokenCsrf })
                    });
                    mostrarAviso(r.mensaje || 'Regla ejecutada', 'exito');
                    consultarEstado();
                });
                item.querySelector('.btn-toggle-hor')?.addEventListener('click', async () => {
                    await peticionJson('api/horarios.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'toggle', id: h.id, csrf_token: tokenCsrf })
                    });
                    cargarHorarios();
                });
                item.querySelector('.btn-borrar-hor')?.addEventListener('click', async () => {
                    const ok = await pedirConfirmacion({
                        titulo: 'Eliminar horario',
                        mensaje: `¿Seguro que querés eliminar el horario "${h.nombre}"?`,
                        textoConfirmar: 'Eliminar',
                        peligro: true
                    });
                    if (!ok) return;
                    await peticionJson('api/horarios.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'eliminar', id: h.id, csrf_token: tokenCsrf })
                    });
                    cargarHorarios();
                });
                cont.appendChild(item);
            });
        } catch (e) {}
    }

    document.getElementById('botonNuevoHorario')?.addEventListener('click', () => abrirModal('modalHorario'));

    document.getElementById('formularioHorario')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const d = await peticionJson('api/horarios.php', {
            method: 'POST',
            body: JSON.stringify({
                operacion: 'crear',
                nombre: document.getElementById('horarioNombre').value.trim(),
                hora: document.getElementById('horarioHora').value,
                dias: document.getElementById('horarioDias').value,
                accion: document.getElementById('horarioAccion').value,
                csrf_token: tokenCsrf
            })
        });
        if (d.ok) {
            e.target.reset();
            cerrarModal('modalHorario');
            mostrarAviso('Horario guardado', 'exito');
            cargarHorarios();
        } else {
            mostrarAviso(d.error || 'No se pudo guardar', 'error');
        }
    });

    // Registro de eventos y CSV
    async function cargarRegistroEventos() {
        if (!esAdmin) return;
        const tbody = document.getElementById('cuerpoTablaRegistro');
        if (!tbody) return;
        const params = new URLSearchParams();
        const fAula = document.getElementById('filtroRegistroAula')?.value || '';
        const fEv = document.getElementById('filtroRegistroEvento')?.value || '';
        const fTxt = document.getElementById('filtroRegistroTexto')?.value.trim() || '';
        if (fAula) params.set('aula_id', fAula);
        if (fEv) params.set('evento', fEv);
        if (fTxt) params.set('q', fTxt);

        try {
            const d = await peticionJson('api/log.php?' + params.toString());
            const items = d.logs || d.eventos || [];
            if (!items.length) {
                tbody.innerHTML = '<tr><td colspan="4" class="estado-vacio-chico">Sin eventos registrados para este filtro.</td></tr>';
                return;
            }
            tbody.innerHTML = items.map(ev => `
                <tr>
                    <td class="codigo-mono">${escaparHtml(String(ev.creado_en || '').slice(11, 19))}</td>
                    <td>${escaparHtml(ev.aula_nombre || 'General')}</td>
                    <td><strong>${escaparHtml(ev.evento)}</strong></td>
                    <td>${escaparHtml(ev.detalle)}</td>
                </tr>
            `).join('');
        } catch (e) {}
    }

    document.getElementById('filtroRegistroAula')?.addEventListener('change', cargarRegistroEventos);
    document.getElementById('filtroRegistroEvento')?.addEventListener('change', cargarRegistroEventos);
    let tmrBusquedaLog = null;
    document.getElementById('filtroRegistroTexto')?.addEventListener('input', () => {
        clearTimeout(tmrBusquedaLog);
        tmrBusquedaLog = setTimeout(cargarRegistroEventos, 260);
    });
    document.getElementById('botonExportarRegistroCsv')?.addEventListener('click', () => {
        const params = new URLSearchParams({ export: 'csv' });
        const fAula = document.getElementById('filtroRegistroAula')?.value || '';
        const fEv = document.getElementById('filtroRegistroEvento')?.value || '';
        const fTxt = document.getElementById('filtroRegistroTexto')?.value.trim() || '';
        if (fAula) params.set('aula_id', fAula);
        if (fEv) params.set('evento', fEv);
        if (fTxt) params.set('q', fTxt);
        window.location.href = 'api/log.php?' + params.toString();
    });

    // Administradores
    async function cargarUsuarios() {
        if (!esAdmin) return;
        const cont = document.getElementById('listaTarjetasUsuarios');
        if (!cont) return;
        try {
            const d = await peticionJson('api/usuarios.php');
            if (!d.ok) return;
            const admins = (d.usuarios || []).filter(u => u.rol === 'admin');
            cont.innerHTML = '';
            admins.forEach(u => {
                const esMio = (u.id === idUsuarioActual);
                const div = document.createElement('div');
                div.className = 'item-lista-admin';
                div.innerHTML = `
                    <div class="item-lista-info">
                        <strong>${escaparHtml(u.nombre_completo)} (${escaparHtml(u.usuario)})</strong>
                        <span>${u.activo ? 'Cuenta activa' : 'Desactivada'}${esMio ? ' · Sesión actual' : ''}</span>
                    </div>
                    <div class="caja-flex separacion-1">
                        <button type="button" class="boton boton-sutil boton-chico btn-ed-usr">Editar</button>
                        ${!esMio ? `<button type="button" class="boton boton-sutil boton-chico btn-tg-usr">${u.activo ? 'Pausar' : 'Activar'}</button>` : ''}
                        ${!esMio ? '<button type="button" class="boton boton-sutil boton-chico texto-peligro btn-rm-usr">Eliminar</button>' : ''}
                    </div>
                `;
                div.querySelector('.btn-ed-usr')?.addEventListener('click', () => {
                    document.getElementById('usrId').value = String(u.id);
                    document.getElementById('usrUsuario').value = u.usuario;
                    document.getElementById('usrNombre').value = u.nombre_completo;
                    const c = document.getElementById('usrClave');
                    c.value = '';
                    c.required = false;
                    c.placeholder = 'Dejar vacío para mantener';
                    document.getElementById('tituloFormularioUsuario').textContent = `Editar: ${u.usuario}`;
                    abrirModal('modalAdmin');
                });
                div.querySelector('.btn-tg-usr')?.addEventListener('click', async () => {
                    await peticionJson('api/usuarios.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'toggle_activo', id: u.id, csrf_token: tokenCsrf })
                    });
                    cargarUsuarios();
                });
                div.querySelector('.btn-rm-usr')?.addEventListener('click', async () => {
                    const ok = await pedirConfirmacion({
                        titulo: 'Eliminar administrador',
                        mensaje: `¿Seguro que querés eliminar la cuenta "${u.usuario}"?`,
                        textoConfirmar: 'Eliminar',
                        peligro: true
                    });
                    if (!ok) return;
                    await peticionJson('api/usuarios.php', {
                        method: 'POST',
                        body: JSON.stringify({ operacion: 'eliminar', id: u.id, csrf_token: tokenCsrf })
                    });
                    cargarUsuarios();
                });
                cont.appendChild(div);
            });
        } catch (e) {}
    }

    document.getElementById('botonNuevoAdmin')?.addEventListener('click', () => {
        document.getElementById('formularioUsuario')?.reset();
        document.getElementById('usrId').value = '0';
        const c = document.getElementById('usrClave');
        c.required = true;
        c.placeholder = 'Mínimo 4 caracteres';
        document.getElementById('tituloFormularioUsuario').textContent = 'Nuevo administrador';
        abrirModal('modalAdmin');
    });

    document.getElementById('formularioUsuario')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const id = parseInt(document.getElementById('usrId').value || '0', 10);
        const d = await peticionJson('api/usuarios.php', {
            method: 'POST',
            body: JSON.stringify({
                operacion: id > 0 ? 'editar' : 'crear',
                id: id,
                usuario: document.getElementById('usrUsuario').value.trim(),
                nombre_completo: document.getElementById('usrNombre').value.trim(),
                rol: 'admin',
                password: document.getElementById('usrClave').value,
                activo: 1,
                csrf_token: tokenCsrf
            })
        });
        if (d.ok) {
            cerrarModal('modalAdmin');
            mostrarAviso('Administrador guardado', 'exito');
            cargarUsuarios();
        } else {
            mostrarAviso(d.error || 'Error al guardar', 'error');
        }
    });

    // Estado de Wi-Fi del Aula
    async function cargarEstadoRedWifi() {
        if (!esAdmin) return;
        try {
            const d = await peticionJson('api/red_wifi.php');
            if (!d.ok) return;
            const elSsid = document.getElementById('redApSsid');
            const elIp = document.getElementById('redApIp');
            const elCli = document.getElementById('redApClientes');
            if (elSsid) elSsid.textContent = d.ap_ssid || 'ControlAula';
            if (elIp) elIp.textContent = d.sta_conectado ? `${d.ap_ip} / ${d.sta_ip}` : (d.ap_ip || '192.168.4.1');
            if (elCli) elCli.textContent = String(d.ap_clientes ?? 0);
        } catch (e) {}
    }

    document.getElementById('formularioWifiOpcional')?.addEventListener('submit', async (e) => {
        e.preventDefault();
        const ssid = document.getElementById('wifiSsidOpcional').value.trim();
        const clave = document.getElementById('wifiClaveOpcional').value;
        mostrarAviso('Conectando al Wi-Fi de la escuela...');
        const d = await peticionJson('api/red_wifi.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'conectar_sta', ssid, clave, csrf_token: tokenCsrf })
        });
        mostrarAviso(d.ok ? d.mensaje : (d.error || 'No se pudo conectar'), d.ok ? 'exito' : 'error');
        cargarEstadoRedWifi();
    });

    document.getElementById('botonModoSoloAp')?.addEventListener('click', async () => {
        const ok = await pedirConfirmacion({
            titulo: 'Restablecer Wi-Fi del aula',
            mensaje: 'El equipo volverá a usar únicamente su propia red Wi-Fi local.',
            textoConfirmar: 'Restablecer',
            peligro: false
        });
        if (!ok) return;
        const d = await peticionJson('api/red_wifi.php', {
            method: 'POST',
            body: JSON.stringify({ operacion: 'solo_ap', csrf_token: tokenCsrf })
        });
        mostrarAviso('Wi-Fi del aula restablecido correctamente', 'exito');
        cargarEstadoRedWifi();
    });

    // ------------------------------------------------------------------------
    // 10. MODULO DE CONTROL POR GESTOS (ACELEROMETRO NATIVO ANDROID + WEB)
    // ------------------------------------------------------------------------
    const selGestoAcel = document.getElementById('selectorGestoAcel');
    const selAccionAcel = document.getElementById('selectorAccionAcel');
    const selSensAcel = document.getElementById('selectorSensibilidadAcel');

    (function restaurarAjustesAcel() {
        try {
            const g = JSON.parse(localStorage.getItem(CLAVE_ACEL) || '{}');
            if (g.gesto && selGestoAcel) selGestoAcel.value = g.gesto;
            if (g.accion && selAccionAcel) selAccionAcel.value = g.accion;
            if (g.sensibilidad && selSensAcel) selSensAcel.value = g.sensibilidad;
        } catch (e) {}
    })();

    function guardarAjustesAcel() {
        try {
            localStorage.setItem(CLAVE_ACEL, JSON.stringify({
                gesto: selGestoAcel?.value || 'inclinacion',
                accion: selAccionAcel?.value || 'alternar_luces',
                sensibilidad: selSensAcel?.value || 'normal'
            }));
        } catch (e) {}
    }

    selGestoAcel?.addEventListener('change', guardarAjustesAcel);
    selAccionAcel?.addEventListener('change', guardarAjustesAcel);
    selSensAcel?.addEventListener('change', guardarAjustesAcel);

    function actualizarIndicadoresGlobalesGesto() {
        const chipAula = document.getElementById('resumenGestosAula');
        const btnChip = chipAula?.closest('.acceso-gestos-chip');
        const puntoLat = document.getElementById('puntoGestosLateral');
        const silueta = document.getElementById('graficoTelefonoInclinacion');
        const pastilla = document.getElementById('pastillaAcelerometro');
        const txtBtn = document.getElementById('textoBotonAcelerometro');

        if (chipAula) {
            chipAula.textContent = acelerometroActivo
                ? 'Control por movimiento: ESCUCHANDO'
                : 'Control por movimiento: inactivo';
        }
        if (btnChip) btnChip.classList.toggle('activo', acelerometroActivo);
        if (puntoLat) puntoLat.style.display = acelerometroActivo ? '' : 'none';
        if (silueta) {
            silueta.classList.toggle('activo', acelerometroActivo);
            if (!acelerometroActivo) silueta.style.transform = 'rotate(0deg)';
        }
        if (pastilla) pastilla.textContent = acelerometroActivo ? 'Activo' : 'Inactivo';
        if (txtBtn) txtBtn.textContent = acelerometroActivo ? 'Detener sensor de movimiento' : 'Activar sensor de movimiento';
    }

    async function dispararAccionAcelerometro() {
        const ahora = Date.now();
        if (ahora - ultimoDisparoAcelMs < 2400) return;
        ultimoDisparoAcelMs = ahora;
        inicioInclinacionMs = 0;

        emitirTono(980, 85);
        if (navigator.vibrate) {
            try { navigator.vibrate([65, 40, 65]); } catch (e) {}
        }

        const pastilla = document.getElementById('pastillaAcelerometro');
        if (pastilla) {
            pastilla.textContent = 'Disparado';
            setTimeout(() => { if (acelerometroActivo) pastilla.textContent = 'Activo'; }, 1300);
        }

        const accion = selAccionAcel?.value || 'alternar_luces';
        if (accion === 'alternar_luces') {
            await cambiarLuces(estadoLucesActual ? 0 : 1);
        } else if (accion === 'modo_proyeccion') {
            await ejecutarEscenaAula('modo_proyeccion');
        } else if (accion === 'cerrar_aula') {
            await peticionJson('api/escenas.php', {
                method: 'POST',
                body: JSON.stringify({ aula_id: aulaActualId, escena: 'cerrar_aula', csrf_token: tokenCsrf })
            });
            mostrarAviso('Aula cerrada por gesto', 'exito');
            await consultarEstado();
        }
    }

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

        const gesto = selGestoAcel?.value || 'inclinacion';
        const sens = selSensAcel?.value || 'normal';
        const umbralesSac = { suave: 15.0, normal: 19.0, fuerte: 24.0 };
        const umbralesInc = { suave: 6.2, normal: 7.4, fuerte: 8.5 };
        const uSac = umbralesSac[sens] || 19.0;
        const uInc = umbralesInc[sens] || 7.4;

        const ahora = Date.now();
        if (ahora - ultimaActualizacionUiAcelMs >= 85) {
            ultimaActualizacionUiAcelMs = ahora;
            const ex = document.getElementById('acelEjeX');
            const ey = document.getElementById('acelEjeY');
            const ez = document.getElementById('acelEjeZ');
            const ef = document.getElementById('acelFuerza');
            const barra = document.getElementById('barraNivelAcel');
            const silueta = document.getElementById('graficoTelefonoInclinacion');

            if (ex) ex.textContent = x.toFixed(1);
            if (ey) ey.textContent = y.toFixed(1);
            if (ez) ez.textContent = z.toFixed(1);
            if (ef) ef.textContent = magnitud.toFixed(1) + ' m/s²';

            if (silueta) {
                const grados = Math.max(-38, Math.min(38, Math.round(-x * 4.2)));
                silueta.style.transform = `rotate(${grados}deg)`;
            }

            if (barra) {
                const pct = gesto === 'inclinacion'
                    ? Math.min(100, Math.round((Math.abs(x) / uInc) * 100))
                    : Math.min(100, Math.round((Math.max(0, magnitud - 9.8) / (uSac - 9.8)) * 100));
                barra.style.width = pct + '%';
            }
        }

        if (gesto === 'sacudida') {
            if (magnitud >= uSac) dispararAccionAcelerometro();
        } else {
            if (Math.abs(x) >= uInc) {
                if (inicioInclinacionMs === 0) inicioInclinacionMs = ahora;
                else if (ahora - inicioInclinacionMs >= 450) dispararAccionAcelerometro();
            } else {
                inicioInclinacionMs = 0;
            }
        }
    }

    window.__recibirAcelerometroNativo = function (x, y, z) {
        procesarLecturaAcelerometro(Number(x || 0), Number(y || 0), Number(z || 0));
    };

    function manejarEventoWebMotion(ev) {
        const ac = ev.accelerationIncludingGravity || ev.acceleration;
        if (!ac) return;
        procesarLecturaAcelerometro(Number(ac.x || 0), Number(ac.y || 0), Number(ac.z || 0));
    }

    function desactivarAcelerometro() {
        acelerometroActivo = false;
        inicioInclinacionMs = 0;
        if (usandoAcelerometroNativo && window.AndroidApp?.detenerAcelerometro) {
            try { window.AndroidApp.detenerAcelerometro(); } catch (e) {}
        }
        usandoAcelerometroNativo = false;
        window.removeEventListener('devicemotion', manejarEventoWebMotion);
        const barra = document.getElementById('barraNivelAcel');
        if (barra) barra.style.width = '0%';
        const aviso = document.getElementById('avisoAcelerometro');
        if (aviso) aviso.textContent = 'Sensor detenido.';
        actualizarIndicadoresGlobalesGesto();
    }

    async function activarAcelerometro() {
        const aviso = document.getElementById('avisoAcelerometro');
        if (window.AndroidApp && typeof window.AndroidApp.iniciarAcelerometro === 'function') {
            if (!window.AndroidApp.iniciarAcelerometro()) {
                if (aviso) aviso.textContent = 'Este teléfono no cuenta con sensor acelerómetro.';
                return;
            }
            acelerometroActivo = true;
            usandoAcelerometroNativo = true;
            recibioLecturaSensor = false;
        } else {
            if (typeof window.DeviceMotionEvent === 'undefined') {
                if (aviso) aviso.textContent = 'Disponible desde teléfonos celulares (recomendado abrir en ControlAula.apk).';
                return;
            }
            if (typeof window.DeviceMotionEvent.requestPermission === 'function') {
                try {
                    const p = await window.DeviceMotionEvent.requestPermission();
                    if (p !== 'granted') return;
                } catch (e) { return; }
            }
            acelerometroActivo = true;
            usandoAcelerometroNativo = false;
            recibioLecturaSensor = false;
            window.addEventListener('devicemotion', manejarEventoWebMotion);
        }

        actualizarIndicadoresGlobalesGesto();
        if (aviso) {
            aviso.textContent = (selGestoAcel?.value === 'sacudida')
                ? 'Agitá el teléfono para disparar la acción.'
                : 'Incliná el teléfono hacia un costado medio segundo para disparar la acción.';
        }

        temporizadorSinSensor = setTimeout(() => {
            if (acelerometroActivo && !recibioLecturaSensor && aviso) {
                aviso.textContent = 'Sin lecturas en navegador web sobre HTTP. Abrí la aplicación instalada ControlAula.apk para usar el sensor físico directo.';
            }
        }, 2000);
    }

    document.getElementById('botonToggleAcelerometro')?.addEventListener('click', () => {
        emitirTono(760, 40);
        if (acelerometroActivo) desactivarAcelerometro();
        else activarAcelerometro();
    });

    // ------------------------------------------------------------------------
    // 11. ARRANQUE INICIAL Y SINCRONIZACION PERIODICA
    // ------------------------------------------------------------------------
    aplicarPreferencias(false);
    actualizarIndicadoresGlobalesGesto();

    cargarAulas().then(() => {
        consultarEstado();
        setInterval(consultarEstado, 3500);
    });

    if (esAdmin) {
        cargarTiposEspacio();
        cargarPerfilesIr();
        cambiarVista('vista-espacios');
    }

})();
