package ar.edu.controlaula;

// =============================================================================
// PROYECTO: Control de Aula - APLICACION ANDROID NATIVA (WEBVIEW + ACELEROMETRO)
// ARCHIVO: MainActivity.java
// Descripcion:
//   Actividad principal de la aplicacion Android ControlAula.apk.
//   Envuelve la interfaz web servida localmente por el ESP32 (por defecto en
//   http://192.168.4.1/) dentro de un visor WebView a pantalla completa con:
//     - Cookies de sesion persistentes y dialogos nativos de Android.
//     - Descarga de reportes CSV e instaladores.
//     - Pantalla de reconexion local si el telefono no esta en el Wi-Fi del ESP32.
//     - Lectura nativa del sensor acelerometro fisico (Sensor.TYPE_ACCELEROMETER)
//       para enviar los ejes X, Y, Z directo a JavaScript sin requerir HTTPS.
// =============================================================================

import android.app.Activity;
import android.app.AlertDialog;
import android.app.DownloadManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.text.InputType;
import android.view.KeyEvent;
import android.webkit.CookieManager;
import android.webkit.DownloadListener;
import android.webkit.JavascriptInterface;
import android.webkit.JsPromptResult;
import android.webkit.JsResult;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.Toast;
import java.util.Locale;

public class MainActivity extends Activity implements SensorEventListener {

    // Constantes para guardar en preferencias del telefono la direccion del ESP32
    private static final String NOMBRE_PREFERENCIAS = "ControlAulaPrefs";
    private static final String CLAVE_URL = "esp32_url";
    private static final String URL_POR_DEFECTO = "http://192.168.4.1/";

    // Visor web principal y direccion actual configurada
    private WebView visorWeb;
    private String urlBaseActual;

    // Gestor y sensor fisico del acelerometro de Android
    private SensorManager gestorSensores;
    private Sensor sensorAcelerometro;
    private boolean acelerometroActivo = false;
    private long ultimoEnvioSensorMs = 0;

    // Gestor de red para forzar enrutamiento por Wi-Fi local aun con 4G encendido
    private ConnectivityManager gestorConectividad;
    private ConnectivityManager.NetworkCallback callbackWifi;

    /**
     * Se ejecuta al abrir la aplicacion: inicializa el acelerometro fisico,
     * configura el WebView, habilita cookies, puente JavaScript nativo y carga
     * la interfaz servida por el ESP32.
     */
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // Inicializar acceso nativo al acelerometro del dispositivo
        gestorSensores = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
        if (gestorSensores != null) {
            sensorAcelerometro = gestorSensores.getDefaultSensor(Sensor.TYPE_ACCELEROMETER);
        }

        // Enlazar la aplicacion directamente al transporte Wi-Fi para evitar que
        // Android desvie 192.168.4.1 hacia datos moviles 4G cuando el aula no tiene Internet
        vincularTraficoAWifiLocal();

        // Recuperar la ultima direccion del ESP32 guardada por el usuario
        SharedPreferences preferencias = getSharedPreferences(NOMBRE_PREFERENCIAS, MODE_PRIVATE);
        urlBaseActual = preferencias.getString(CLAVE_URL, URL_POR_DEFECTO);

        visorWeb = new WebView(this);
        setContentView(visorWeb);

        // Configuracion del motor web para ejecutar la interfaz sin restricciones
        WebSettings ajustes = visorWeb.getSettings();
        ajustes.setJavaScriptEnabled(true);
        ajustes.setDomStorageEnabled(true);
        ajustes.setDatabaseEnabled(true);
        ajustes.setCacheMode(WebSettings.LOAD_DEFAULT);
        ajustes.setUseWideViewPort(true);
        ajustes.setLoadWithOverviewMode(true);
        ajustes.setSupportZoom(false);
        ajustes.setBuiltInZoomControls(false);
        ajustes.setMixedContentMode(WebSettings.MIXED_CONTENT_ALWAYS_ALLOW);

        // Habilitar cookies para mantener iniciada la sesion CA_SID del ESP32
        CookieManager gestorCookies = CookieManager.getInstance();
        gestorCookies.setAcceptCookie(true);
        gestorCookies.setAcceptThirdPartyCookies(visorWeb, true);

        // Exponer el objeto window.AndroidApp para comunicacion entre la web y Android
        visorWeb.addJavascriptInterface(new PuenteNativo(), "AndroidApp");

        // Adaptar alert(), confirm() y prompt() de JavaScript a dialogos nativos de Android
        visorWeb.setWebChromeClient(new WebChromeClient() {
            @Override
            public boolean onJsAlert(WebView vista, String url, String mensaje, final JsResult resultado) {
                new AlertDialog.Builder(MainActivity.this)
                    .setTitle("Control de Aula")
                    .setMessage(mensaje)
                    .setPositiveButton("Aceptar", (dialogo, boton) -> resultado.confirm())
                    .setOnCancelListener(dialogo -> resultado.cancel())
                    .show();
                return true;
            }

            @Override
            public boolean onJsConfirm(WebView vista, String url, String mensaje, final JsResult resultado) {
                new AlertDialog.Builder(MainActivity.this)
                    .setTitle("Confirmar")
                    .setMessage(mensaje)
                    .setPositiveButton("Sí", (dialogo, boton) -> resultado.confirm())
                    .setNegativeButton("Cancelar", (dialogo, boton) -> resultado.cancel())
                    .setOnCancelListener(dialogo -> resultado.cancel())
                    .show();
                return true;
            }

            @Override
            public boolean onJsPrompt(WebView vista, String url, String mensaje, String valorDefecto, final JsPromptResult resultado) {
                final EditText campoEntrada = new EditText(MainActivity.this);
                campoEntrada.setInputType(InputType.TYPE_CLASS_TEXT);
                campoEntrada.setText(valorDefecto);
                new AlertDialog.Builder(MainActivity.this)
                    .setTitle("Control de Aula")
                    .setMessage(mensaje)
                    .setView(campoEntrada)
                    .setPositiveButton("Aceptar", (dialogo, boton) -> resultado.confirm(campoEntrada.getText().toString()))
                    .setNegativeButton("Cancelar", (dialogo, boton) -> resultado.cancel())
                    .setOnCancelListener(dialogo -> resultado.cancel())
                    .show();
                return true;
            }
        });

        // Permitir descargar archivos exportados (historial CSV o instalador APK)
        visorWeb.setDownloadListener(new DownloadListener() {
            @Override
            public void onDownloadStart(String url, String agenteUsuario, String disposicion, String tipoMime, long longitud) {
                try {
                    DownloadManager.Request solicitud = new DownloadManager.Request(Uri.parse(url));
                    String cookies = CookieManager.getInstance().getCookie(url);
                    if (cookies != null) solicitud.addRequestHeader("Cookie", cookies);
                    solicitud.setMimeType(tipoMime);
                    solicitud.setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
                    String nombreArchivo = url.endsWith(".apk") ? "ControlAula.apk" : "historial_control_aula.csv";
                    solicitud.setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, nombreArchivo);
                    DownloadManager gestorDescargas = (DownloadManager) getSystemService(Context.DOWNLOAD_SERVICE);
                    if (gestorDescargas != null) {
                        gestorDescargas.enqueue(solicitud);
                        Toast.makeText(MainActivity.this, "Descargando " + nombreArchivo + "...", Toast.LENGTH_SHORT).show();
                    }
                } catch (Exception excepcion) {
                    Toast.makeText(MainActivity.this, "No se pudo descargar el archivo", Toast.LENGTH_SHORT).show();
                }
            }
        });

        // Detectar fin de carga y errores de red para mostrar la pantalla de reconexion
        visorWeb.setWebViewClient(new WebViewClient() {
            @Override
            public void onPageStarted(WebView vista, String url, Bitmap icono) {
                super.onPageStarted(vista, url, icono);
            }

            @Override
            public void onPageFinished(WebView vista, String url) {
                super.onPageFinished(vista, url);
                CookieManager.getInstance().flush();
            }

            @Override
            public void onReceivedError(WebView vista, WebResourceRequest solicitud, WebResourceError error) {
                if (solicitud != null && solicitud.isForMainFrame()) {
                    mostrarPantallaDesconectado();
                }
            }

            @SuppressWarnings("deprecation")
            @Override
            public void onReceivedError(WebView vista, int codigoError, String descripcion, String urlFallida) {
                mostrarPantallaDesconectado();
            }
        });

        visorWeb.loadUrl(urlBaseActual);
    }

    /**
     * Recibe cada lectura del acelerometro fisico de Android y la envia a
     * panel.js mediante evaluateJavascript() cada ~75 ms.
     */
    @Override
    public void onSensorChanged(SensorEvent evento) {
        if (!acelerometroActivo || evento == null || evento.sensor == null) return;
        if (evento.sensor.getType() != Sensor.TYPE_ACCELEROMETER) return;

        long ahora = System.currentTimeMillis();
        if (ahora - ultimoEnvioSensorMs < 75) return;
        ultimoEnvioSensorMs = ahora;

        final float x = evento.values[0];
        final float y = evento.values[1];
        final float z = evento.values[2];
        final String llamadaJs = String.format(
            Locale.US,
            "if(window.__recibirAcelerometroNativo){window.__recibirAcelerometroNativo(%.3f,%.3f,%.3f);}",
            x, y, z
        );
        runOnUiThread(() -> {
            if (visorWeb != null) {
                visorWeb.evaluateJavascript(llamadaJs, null);
            }
        });
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int precision) {
        // No se requiere accion especial ante cambios de precision
    }

    /**
     * Fuerza a Android a enviar todas las peticiones HTTP del WebView por la
     * interfaz Wi-Fi activa aunque la red ControlAula no tenga salida a Internet.
     */
    private void vincularTraficoAWifiLocal() {
        try {
            gestorConectividad = (ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            if (gestorConectividad == null) return;

            for (Network red : gestorConectividad.getAllNetworks()) {
                NetworkCapabilities cap = gestorConectividad.getNetworkCapabilities(red);
                if (cap != null && cap.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) {
                    gestorConectividad.bindProcessToNetwork(red);
                    break;
                }
            }

            NetworkRequest solicitudWifi = new NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .build();

            callbackWifi = new ConnectivityManager.NetworkCallback() {
                @Override
                public void onAvailable(Network red) {
                    if (gestorConectividad != null) {
                        gestorConectividad.bindProcessToNetwork(red);
                    }
                }

                @Override
                public void onLost(Network red) {
                    if (gestorConectividad != null) {
                        gestorConectividad.bindProcessToNetwork(null);
                    }
                }
            };
            gestorConectividad.registerNetworkCallback(solicitudWifi, callbackWifi);
        } catch (Exception ignored) {
        }
    }

    /**
     * Dibuja una pagina local informativa cuando el telefono todavia no esta
     * conectado al Wi-Fi del ESP32, permitiendo reintentar o cambiar la IP.
     */
    private void mostrarPantallaDesconectado() {
        String urlSegura = urlBaseActual.replace("\"", "");
        String html = "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'>"
            + "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            + "<style>"
            + "body{margin:0;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;background:#0b0f17;color:#f1f5f9;display:flex;align-items:center;justify-content:center;min-height:100vh;padding:20px;box-sizing:border-box;}"
            + ".tarjeta{background:#131c2b;border:1px solid #233044;border-radius:18px;padding:26px 22px;max-width:380px;width:100%;box-shadow:0 16px 40px rgba(0,0,0,.5);}"
            + "h1{font-size:19px;margin:0 0 6px;color:#fff;letter-spacing:-0.02em;}p{font-size:13.5px;color:#94a3b8;line-height:1.45;margin:0 0 16px;}"
            + ".caja-datos{background:#0f1724;border-radius:12px;padding:12px 14px;font-size:13px;margin-bottom:16px;border:1px solid #233044;line-height:1.6;}"
            + ".caja-datos b{color:#60a5fa;}input{width:100%;padding:10px 12px;border-radius:10px;border:1px solid #334155;background:#0b0f17;color:#fff;font-size:14px;box-sizing:border-box;margin-bottom:10px;outline:none;}"
            + "button{width:100%;padding:11px;border:0;border-radius:10px;background:#2563eb;color:#fff;font-size:14.5px;font-weight:600;cursor:pointer;margin-bottom:8px;}"
            + "button.secundario{background:#1a2536;border:1px solid #233044;color:#cbd5e1;font-size:13px;}"
            + "</style></head><body><div class='tarjeta'>"
            + "<h1>Conectate al módulo del aula</h1>"
            + "<p>Seleccioná la red Wi-Fi local del equipo para abrir el panel de control.</p>"
            + "<div class='caja-datos'>Red Wi-Fi: <b>ControlAula</b><br>Contraseña: <b>12345678</b><br>Dirección: <b>" + urlSegura + "</b></div>"
            + "<button onclick='AndroidApp.reintentar()'>Reintentar conexión</button>"
            + "<input id='campoIp' value='" + urlSegura + "' placeholder='http://192.168.4.1/'>"
            + "<button class='secundario' onclick='AndroidApp.cambiarUrl(document.getElementById(\"campoIp\").value)'>Actualizar dirección</button>"
            + "</div></body></html>";
        visorWeb.loadDataWithBaseURL("about:blank", html, "text/html", "UTF-8", null);
    }

    /**
     * Puente invocable desde el codigo JavaScript de la pagina web mediante window.AndroidApp.
     */
    private class PuenteNativo {
        @JavascriptInterface
        public void reintentar() {
            runOnUiThread(() -> {
                vincularTraficoAWifiLocal();
                visorWeb.loadUrl(urlBaseActual);
            });
        }

        @JavascriptInterface
        public void cambiarUrl(String nuevaDireccion) {
            if (nuevaDireccion == null) return;
            String limpia = nuevaDireccion.trim();
            if (limpia.length() == 0) limpia = URL_POR_DEFECTO;
            if (!limpia.startsWith("http://") && !limpia.startsWith("https://")) {
                limpia = "http://" + limpia;
            }
            if (!limpia.endsWith("/")) limpia += "/";
            final String urlFinal = limpia;
            urlBaseActual = urlFinal;
            getSharedPreferences(NOMBRE_PREFERENCIAS, MODE_PRIVATE).edit().putString(CLAVE_URL, urlFinal).apply();
            runOnUiThread(() -> visorWeb.loadUrl(urlFinal));
        }

        @JavascriptInterface
        public boolean tieneAcelerometro() {
            return sensorAcelerometro != null;
        }

        @JavascriptInterface
        public boolean iniciarAcelerometro() {
            if (gestorSensores == null || sensorAcelerometro == null) return false;
            acelerometroActivo = true;
            runOnUiThread(() -> {
                gestorSensores.unregisterListener(MainActivity.this);
                gestorSensores.registerListener(MainActivity.this, sensorAcelerometro, SensorManager.SENSOR_DELAY_UI);
            });
            return true;
        }

        @JavascriptInterface
        public void detenerAcelerometro() {
            acelerometroActivo = false;
            runOnUiThread(() -> {
                if (gestorSensores != null) {
                    gestorSensores.unregisterListener(MainActivity.this);
                }
            });
        }
    }

    /**
     * Permite usar el boton Atras del telefono para retroceder dentro del historial web.
     */
    @Override
    public boolean onKeyDown(int codigoTecla, KeyEvent evento) {
        if (codigoTecla == KeyEvent.KEYCODE_BACK && visorWeb != null && visorWeb.canGoBack()) {
            visorWeb.goBack();
            return true;
        }
        return super.onKeyDown(codigoTecla, evento);
    }

    /**
     * Reanuda la escucha del acelerometro si estaba activa al volver a la app.
     */
    @Override
    protected void onResume() {
        super.onResume();
        if (acelerometroActivo && gestorSensores != null && sensorAcelerometro != null) {
            gestorSensores.registerListener(this, sensorAcelerometro, SensorManager.SENSOR_DELAY_UI);
        }
    }

    /**
     * Pausa el acelerometro y guarda cookies en disco al pasar a segundo plano.
     */
    @Override
    protected void onPause() {
        super.onPause();
        if (gestorSensores != null) {
            gestorSensores.unregisterListener(this);
        }
        CookieManager.getInstance().flush();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        try {
            if (gestorConectividad != null && callbackWifi != null) {
                gestorConectividad.unregisterNetworkCallback(callbackWifi);
            }
        } catch (Exception ignored) {
        }
    }
}
