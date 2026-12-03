# Monitoreo de cuarto frío (ESP32 + HMI Django)

Una ESP32 lee 4 sensores de temperatura y humedad y 1 radar de presencia, y
publica los datos por MQTT. Un HMI web en Django los guarda, los muestra en vivo
y permite ver gráficas, estadísticas y descargar CSV.

```
Sensores XY-MD03 (x4) ──RS485──┐
                               ├── ESP32 ──WiFi/MQTT──> Mosquitto ──> escuchar_mqtt ──> SQLite ──> HMI web
Radar HLK-LD2410C (x1) ──OUT───┘                        (laptop)       (Django)                   (runserver)
```

El formato del mensaje MQTT está en [FORMATO_MQTT.md](FORMATO_MQTT.md). Ese
archivo es la referencia única: si cambia el mensaje, se actualiza primero ahí.

## Contenido del repositorio

| Ruta | Qué es |
|---|---|
| [main/](main/) | Firmware de la ESP32 (ESP-IDF, C) |
| [main/config_pins.h](main/config_pins.h) | Pines y cantidad de sensores |
| [main/Kconfig.projbuild](main/Kconfig.projbuild) | Opción `menuconfig` para la dirección del broker MQTT |
| [hmi-django/](hmi-django/) | HMI web (Django) |
| [hmi-django/simulador_sensor.py](hmi-django/simulador_sensor.py) | Simula la ESP32 para probar el HMI sin hardware |
| [FORMATO_MQTT.md](FORMATO_MQTT.md) | Formato del mensaje ESP32 → HMI |
| [.devcontainer/](.devcontainer/) | Contenedor de VS Code con ESP-IDF instalado |

## Requisitos

### Hardware

- ESP32 DevKit (por ejemplo, DOIT ESP32 DevKit V1). Usa el LED integrado en GPIO2.
- 4 sensores XY-MD03 de temperatura y humedad (Modbus RTU sobre RS485).
- 1 módulo convertidor RS485 (TTL ↔ RS485).
- 1 radar de presencia HLK-LD2410C (se usa solo su salida OUT).
- Una laptop en la misma red WiFi que la ESP32, que corre Mosquitto y el HMI.

### Software

- **Firmware:** ESP-IDF 6.1 (el proyecto se compiló con esa versión, ver
  `dependencies.lock`). Se puede instalar localmente o usar el devcontainer
  (Docker con `espressif/idf`).
- **HMI:** Python 3.10 o más nuevo, con Django 5.2.17 y paho-mqtt 2.1.0
  ([hmi-django/requirements.txt](hmi-django/requirements.txt)).
- **Broker:** Mosquitto.

## Conexiones

Todos los pines están en la fila izquierda del DevKit.

| Señal | Pin ESP32 | Va a |
|---|---|---|
| RS485 TX | GPIO33 | RX del módulo RS485 |
| RS485 RX | GPIO32 | TX del módulo RS485 |
| Radar | GPIO26 | OUT del HLK-LD2410C |
| LED de estado | GPIO2 | LED integrado de la placa |

- Los 4 XY-MD03 van en el mismo bus RS485 (A con A, B con B), a 9600 baudios.
  Cada uno tiene su dirección Modbus del 1 al 4:

  | Dirección | Sección en el HMI |
  |---|---|
  | 1 | Sección A |
  | 2 | Sección B |
  | 3 | Sección C |
  | 4 | Sección D |

- El radar vigila todo el cuarto (Secciones A a D). Hubo un segundo radar, pero
  se quitó el 1 de diciembre de 2026.
- **Pines que no se deben usar para el radar:**
  - GPIO5 y los demás pines de arranque: en algunas placas marcan presencia sin
    sensor conectado.
  - GPIO12: si está en alto al arrancar, la placa no bootea.
  - GPIO34 a 39: no tienen pull-down interna y quedan flotando.

  Los detalles están en [config_pins.h](main/config_pins.h).

### Cambiar la dirección Modbus de un sensor

Los XY-MD03 vienen de fábrica con la dirección 1. Para cambiarla:

1. Conecta **solo ese sensor** al bus.
2. En [main/main.c](main/main.c), pon `MODO_CAMBIAR_DIRECCION` en `1`. Ajusta
   `DIRECCION_ACTUAL` (la que tiene ahora) y `DIRECCION_NUEVA` (la que quieres).
3. Compila y flashea. El monitor serie indica si el cambio funcionó.
4. Regresa `MODO_CAMBIAR_DIRECCION` a `0` y vuelve a flashear.

## Firmware (ESP32)

### Configuración (una sola vez)

```bash
idf.py set-target esp32
idf.py menuconfig
```

En `menuconfig` hay que llenar dos menús:

- **Example Connection Configuration:** nombre (SSID) y contraseña del WiFi.
  En el mismo menú, **Maximum retry** debe quedar en `-1` (ver abajo).
- **Configuracion MQTT → Broker URL:** dirección de la laptop con Mosquitto, por
  ejemplo `mqtt://192.168.0.80`. Para ver la IP de la laptop usa `hostname -I`
  en Linux o `ipconfig` en Windows.

`sdkconfig` y `sdkconfig.defaults` no se suben a git porque guardan la
contraseña del WiFi. Cada quien tiene su propia copia. Un ejemplo de
`sdkconfig.defaults`:

```
CONFIG_BROKER_URL="mqtt://192.168.0.80:1883"
CONFIG_EXAMPLE_CONNECT_WIFI=y
CONFIG_EXAMPLE_WIFI_SSID="nombre_de_la_red"
CONFIG_EXAMPLE_WIFI_PASSWORD="contraseña"
CONFIG_EXAMPLE_WIFI_CONN_MAX_RETRY=-1
```

> **Importante: `CONFIG_EXAMPLE_WIFI_CONN_MAX_RETRY=-1`.** El valor de fábrica
> es `6`. Con ese valor, si el WiFi se corta y fallan 7 reconexiones seguidas
> (por ejemplo, porque el router tarda en volver), la ESP32 **deja de intentar
> para siempre**. Sigue midiendo, pero ya no manda datos hasta que se
> reinicia. Con `-1` reintenta sin límite. Si ya tenías un `sdkconfig`
> generado, cambia el valor también ahí (o en `menuconfig`), porque
> `sdkconfig.defaults` solo se aplica cuando `sdkconfig` no existe.

### Compilar, flashear y ver el monitor serie

```bash
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor     # en Windows: -p COM3 (el puerto que aparezca)
```

Para salir del monitor: `Ctrl+]`.

En Linux, si no tienes permiso sobre el puerto, agrega tu usuario al grupo
`dialout` (`sudo usermod -aG dialout $USER`) y vuelve a iniciar sesión.

### Qué hace el firmware

- **Radar:** lo lee cada 0.5 s.
- **Temperatura:** lee los 4 sensores cada 10 s, en una tarea aparte (leer los
  4 tarda unos 1.4 s).
- **Publicación:** publica en el topic `cuartofrio/datos` en tres casos:
  - al instante cuando cambia la presencia,
  - cuando hay una lectura nueva de temperatura,
  - y, si nada cambia, cada 2 s.
- El WiFi y MQTT arrancan en segundo plano, así que los sensores funcionan
  aunque no haya red.
- **Reconexión:** el WiFi no usa ahorro de energía y MQTT revisa la conexión
  cada 30 s. Si un corte se arregla solo, la ESP32 se reconecta sin
  intervención. Si pasan 5 minutos sin conexión MQTT, la ESP32 se reinicia
  sola. Por eso, si la laptop con Mosquitto está apagada, la ESP32 se
  reinicia cada 5 minutos; es normal.

### LED de estado (GPIO2)

| LED | Significado |
|---|---|
| Encendido fijo | Los 4 sensores de temperatura responden |
| Parpadeo lento (1 por segundo) | Algunos sensores responden |
| Parpadeo rápido (4 por segundo) | Ningún sensor responde |
| Parpadeo muy rápido (10 por segundo) | Falló el arranque (RS485 o radar) |

## Broker MQTT (Mosquitto)

Mosquitto corre en la laptop del HMI, en el puerto 1883.

```bash
# Ubuntu / Debian
sudo apt install mosquitto mosquitto-clients
```

Desde la versión 2, Mosquitto solo acepta conexiones de la misma laptop. Para
que la ESP32 se pueda conectar, crea el archivo
`/etc/mosquitto/conf.d/cuarto_frio.conf` con:

```
listener 1883 0.0.0.0
allow_anonymous true
```

Después reinicia el servicio y deja pasar el puerto en el firewall si hace falta:

```bash
sudo systemctl restart mosquitto
sudo ufw allow 1883/tcp
```

Para ver los mensajes que llegan (sirve para revisar que la ESP32 sí publica):

```bash
mosquitto_sub -h localhost -t cuartofrio/datos -v
```

## HMI (Django)

### Instalación (una sola vez)

```bash
cd hmi-django
python3 -m venv venv
source venv/bin/activate          # en Windows: venv\Scripts\activate
pip install -r requirements.txt
python manage.py migrate
```

### Uso diario

Hacen falta **dos terminales**, las dos dentro de `hmi-django` y con el venv
activado:

```bash
# Terminal 1: escucha MQTT y guarda cada mensaje en la base de datos
python manage.py escuchar_mqtt

# Terminal 2: servidor web
python manage.py runserver
```

Luego abre <http://127.0.0.1:8000/>.

Sin `escuchar_mqtt` la página abre, pero no llegan datos nuevos.

### Páginas

| URL | Qué muestra |
|---|---|
| `/` | Panel en vivo con las 4 secciones (temperatura, humedad y estado del sensor) y la presencia |
| `/grafica/` | Gráfica en vivo de la última hora |
| `/historial/` | Estadísticas por rango de fechas: gráfica, mínimo, máximo, promedio e interrupciones de datos |
| `/datos/` | Tabla de lecturas con filtro de fechas y botón para descargar CSV |
| `/api/ultima/` | Última lectura en JSON |
| `/api/stream/` | Lecturas en vivo (Server-Sent Events) |

### Comportamiento importante

- **Sensor desconectado:** si un sensor no responde (`ok_N` falso), el panel lo
  marca en rojo como "Sensor desconectado". Sus valores se guardan vacíos y no
  entran en gráficas ni promedios.
- **Retención:** `escuchar_mqtt` borra cada hora las lecturas con más de 30
  días. Para cambiarlo, edita `DIAS_RETENCION` en
  [models.py](hmi-django/sensores/models.py).
- **Nombres:** los nombres de las secciones y de la zona de presencia se
  cambian en [views.py](hmi-django/sensores/views.py) (`NOMBRES_SECCIONES` y
  `ZONAS_PRESENCIA`).
- **Horas:** la base de datos guarda las horas en UTC. Las páginas y el CSV las
  muestran en la hora local del navegador.
- **Acceso desde otro equipo:** el HMI solo se abre desde la misma laptop. Para
  verlo desde otra computadora:
  1. agrega la IP de la laptop a `ALLOWED_HOSTS` en
     [settings.py](hmi-django/hmi/settings.py);
  2. arranca el servidor con `python manage.py runserver 0.0.0.0:8000`.

### Probar sin la ESP32

Con Mosquitto y `escuchar_mqtt` corriendo, en otra terminal:

```bash
python simulador_sensor.py              # los 4 sensores funcionando
python simulador_sensor.py --falla 3    # la Sección C "no responde"
python simulador_sensor.py --falla 1 4  # fallan las Secciones A y D
```

### Pruebas automáticas

```bash
python manage.py test sensores
```

Usan una base de datos temporal, así que no tocan `db.sqlite3`.

### Base de datos y migraciones

- La base de datos es `hmi-django/db.sqlite3`. No se sube a git.
- Cada vez que bajes cambios (`git pull`), corre `python manage.py migrate`. Si
  `runserver` dice *"You have N unapplied migration(s)"*, falta este paso, y
  mientras tanto pueden fallar los guardados de lecturas nuevas.
- Antes de una migración que borra datos, conviene respaldar la base. Los
  archivos `db.sqlite3.respaldo*` también están ignorados por git:

  ```bash
  cp db.sqlite3 db.sqlite3.respaldo-$(date +%F)
  ```

## Problemas comunes

| Síntoma | Qué revisar |
|---|---|
| El panel dice "sin comunicación" | ¿Está corriendo `escuchar_mqtt`? ¿Llegan mensajes en `mosquitto_sub`? |
| La ESP32 no se conecta al broker | La IP en `menuconfig` (Broker URL), la configuración `listener 1883 0.0.0.0` de Mosquitto, el firewall y que la ESP32 y la laptop estén en la misma red |
| Los datos dejan de llegar después de un rato y vuelven al desconectar y conectar la ESP32 | Que `CONFIG_EXAMPLE_WIFI_CONN_MAX_RETRY` sea `-1` en `sdkconfig` (ver [Configuración](#configuración-una-sola-vez)). Con el monitor serie conectado, el mensaje `Wi-Fi disconnected <código>` dice la causa del corte |
| Una sección sale "Sensor desconectado" | El cableado A/B del bus, la dirección Modbus del sensor y su alimentación |
| Ningún sensor responde (LED parpadeo rápido) | TX/RX invertidos entre la ESP32 y el módulo RS485 (GPIO33 → RX, GPIO32 → TX) |
| La presencia siempre está activa sin nadie | El pin del radar (ver las notas de [config_pins.h](main/config_pins.h)) y la sensibilidad del LD2410C |
| `escuchar_mqtt` muestra "Mensaje inválido ignorado" | Que el firmware mande el formato de [FORMATO_MQTT.md](FORMATO_MQTT.md) |
