# Control de Aula - Modo 100% Autónomo en ESP32

Sistema IoT autónomo para el control remoto de **iluminación (relé 220V)**, **aire acondicionado (IR)** y **proyector multimedia (IR)** sin servidor externo, sin Docker y sin dependencia de Internet.

Toda la aplicación web (**PWA offline**), las APIs, la base de datos persistente (**LittleFS**) y el instalador de la **App Android (`.apk`)** viven directamente dentro de la memoria Flash del **ESP32**.

---

## Cómo Conectarse y Usar el Sistema

1. **Punto de Acceso Wi-Fi propio del ESP32 (siempre activo):**
   - **Red Wi-Fi (SSID):** `ControlAula`
   - **Contraseña:** `12345678`
   - **Dirección Web:** `http://192.168.4.1` o `http://controlaula.local` *(mDNS + Portal Cautivo)*
2. **Modo Dual (`AP + STA`):**
   - Si alguna de las redes Wi-Fi configuradas en `config.h` está al alcance, el ESP32 se conecta automáticamente en paralelo (sincronizando la hora local de Argentina `UTC-3` por NTP) sin apagar su propia red `ControlAula`.
3. **App Nativa de Android (`.apk`):**
   - Incluida en `control-aula/app_android/ControlAula.apk` (y descargable directamente desde el propio ESP32) para abrir el panel a pantalla completa apuntando a `http://192.168.4.1/`.

---

## Características Principales

### 1. Firmware Todo-en-Uno (`v3.1.0-ESP32-LOCAL`)
- **Interfaz Web y PWA 100% Sin Conexión (`web_assets.h` en PROGMEM):** Pantalla de acceso, Panel Docente, Panel de Administración, hoja de estilos propia en español, íconos vectoriales SVG embebidos y Service Worker comprimidos con **GZIP** en memoria Flash (cero dependencias externas).
- **Base de Datos Persistente en Flash (`storage_db.h` sobre LittleFS `/db.json`):** Almacena espacios/aulas, tipos de espacio personalizados, horarios de cierre automático, cuentas de usuarios/administradores (con hash `SHA-256` con sal), sesiones con protección CSRF, preferencias de apariencia, capturas IR e historial de eventos.
- **Horarios de Cierre Automático:** Ejecuta apagados programados por hora, días de la semana y servicio (*Todo*, *Luces*, *Aires* o *Proyectores*) para ahorro energético.
- **Control IR y Relé con seguridad:**
  - **Relé de iluminación:** `GPIO 26` (activo en `HIGH`; inicia siempre apagado en `LOW` y conectado al borne `NO` por seguridad).
  - **Emisor IR de alta potencia (Transistor BC337 + 2 LEDs IR en serie):** `GPIO 18` — Proyector **Epson** (`NEC` 32-bit, 38 kHz, con segundo pulso automático no bloqueante a los 2 s para confirmar el apagado) y Aire Acondicionado **BGH / Star Series** (`COOLIX` 24-bit, 38 kHz).
  - **Receptor IR (KY-022):** `GPIO 15` (buffer de 1024 muestras para clonar controles remotos).
  - **LED indicador de estado:** `GPIO 2`.

### 2. Interfaz Docente y Panel de Administración
- **Vista Docente / Espacio:** Escenas rápidas de 1 clic (*Modo Proyección*, *Iniciar Clase*, *Cerrar Aula*), controles de Aire, Luces y Proyector (HDMI 1/2, VGA, Congelar Imagen, Pantalla en Negro y Volumen) y Centro de Configuración (Modo Claro/Oscuro/Automático, paleta de colores, escala de texto y grados **°C / °F**).
- **Panel de Administración (4 pestañas):**
  - **Gestión de Aulas:** Tarjetas de resumen en tiempo real, apagado selectivo global (*Luces*, *Aires*, *Proyectores* o *Todo*), buscador y filtros, gestión de **Tipos de Espacio personalizados** y catálogo simplificado de salones.
  - **Horarios Automáticos:** Reglas programables con botón de prueba inmediata.
  - **Administradores:** Gestión de cuentas administrativas para directivos y preceptores.
  - **Registro de Eventos:** Auditoría filtrable con exportación directa a **Excel (CSV)**.

### 3. App Android y Carcasa 3D
- **App Android (`control-aula/app_android/`):** WebView nativa (`MainActivity.java`) con URL configurable, cookies persistentes, diálogos nativos y gestor de descargas para reportes CSV y actualizaciones.
- **Carcasa 3D (`control-aula/carcasa_3d/`):** Diseño triangular ventilado en OpenSCAD y archivos `.stl` listos para imprimir, con rótulas orientables para los LEDs IR, planos de armado y visor 3D interactivo.

---

## Estructura del Proyecto

```text
├── README.md
└── control-aula/
    ├── app_android/                      # App nativa Android (WebView) y APK compilado
    │   ├── ControlAula.apk               # Instalador listo para Android
    │   ├── AndroidManifest.xml
    │   ├── res/
    │   └── src/ar/edu/controlaula/
    │       └── MainActivity.java
    ├── carcasa_3d/                       # Carcasa triangular 3D (.stl, .scad, planos y visor)
    └── esp32/
        ├── generar_web_assets.py         # Empaquetador GZIP -> PROGMEM (web_assets.h)
        ├── web_src/                      # Fuentes HTML/CSS/JS/íconos para regenerar web_assets.h
        └── control_aula/                 # Proyecto principal de Arduino IDE
            ├── control_aula.ino          # Firmware completo standalone (servidor + APIs + IR + relé)
            ├── config.h                  # AP Wi-Fi, redes STA, pines y códigos IR
            ├── storage_db.h              # Base de datos persistente en LittleFS (/db.json)
            └── web_assets.h              # Interfaz web y PWA comprimidas en PROGMEM
```

---

## Credenciales de Acceso por Defecto

| Rol | Usuario | Contraseña | Permisos |
| :--- | :--- | :--- | :--- |
| **Administrador** | `admin` | `admin123` | Acceso total: tablero multi-aula, tipos de espacio, alta/edición de salones, horarios automáticos, administradores y auditoría |
| **Aula 101** | `Aula 101` *(o `aula101`)* | `aula123` | Control exclusivo del Aula 101 |
| **Laboratorio 1** | `Laboratorio 1 - Informática` *(o `lab1`)* | `lab123` | Control exclusivo del Laboratorio 1 |
| **Taller 1** | `Taller de Electrónica` *(o `taller1`)* | `taller123` | Control exclusivo del Taller de Electrónica |

---

## Compilación y Carga en el ESP32 (Arduino IDE)

1. Abrir `control-aula/esp32/control_aula/control_aula.ino` en **Arduino IDE**.
2. Instalar las librerías **IRremoteESP8266** y **ArduinoJson** (v6 o v7).
3. Seleccionar la placa **ESP32 Dev Module** (con partición **Default 4MB with spiffs** o **Minimal SPIFFS** para soportar Flash + LittleFS).
4. *(Opcional)* Si modificás algún archivo dentro de `control-aula/esp32/web_src/`, ejecutá `python control-aula/esp32/generar_web_assets.py` para regenerar `web_assets.h` antes de compilar.
5. Compilar y cargar en el ESP32.
