# Plan de migración a C++

## Alcance

La nueva versión de HwWidgets se desarrollará íntegramente en `HwWidgetC++`, usando la aplicación C# 0.1.1 como referencia de comportamiento. Se conservarán sus funciones de monitorización y personalización y se implementará la [interfaz AMD aprobada](concepto-gui-amd.png).

Las decisiones técnicas y sus cambios se registran en [desiciones.md](desiciones.md). Este plan describe el orden de implementación y las comprobaciones de cada etapa.

## 1. Entorno de desarrollo y dependencias

### Disponibilidad constatada en el equipo

| Herramienta o componente | Estado |
|---|---|
| Visual Studio Build Tools 2026 | Instalado |
| MSVC x64 14.52.37025 | Localizado |
| CMake 4.3.1-msvc1 | Localizado y ejecutado |
| Ninja 1.13.2 | Localizado y ejecutado |
| Windows SDK 10.0.26100.0 | Localizado, con cabeceras Direct2D y DirectWrite |
| Git | Disponible |
| PawnIO 2.2.0.0 | Instalación registrada, según la comprobación anterior |
| Inno Setup 6 | No localizado en las rutas habituales |
| AMD Ryzen Master Monitoring SDK | Pendiente de localizar y validar |
| AMD ADLX SDK | Pendiente de obtener y validar |

Se propone emplear C++20 como base de compilación, con CMake y MSVC x64. Falta ejecutar una compilación mínima en este entorno, ya que los binarios de compilación se localizan dentro de Build Tools.

Cuando resulte necesario incorporar software o controladores se solicitará autorización previamente, tal como se acordó para las dependencias del proyecto.

## 2. Estructura prevista

```text
HwWidgetC++/
├── CMakeLists.txt
├── CMakePresets.json
├── mds/                      Decisiones, planificación y referencia visual
├── src/
│   ├── core/                 Modelos, monitorización, configuración y registros
│   │   ├── metrics/
│   │   ├── sensors/
│   │   │   ├── windows/       CPU y RAM a través de Win32
│   │   │   ├── amd/          Ryzen Master y ADLX
│   │   │   ├── nvidia/       NVAPI / NVML
│   │   │   ├── intel/        IGCL
│   │   │   └── pawnio/       Sensores adicionales
│   │   ├── frames/           FPS y detección de juegos
│   │   ├── config/
│   │   └── logging/
│   ├── app/                  Arranque y coordinación de la aplicación
│   │   ├── ui/               Ventanas, widgets y renderizado
│   │   └── windows/          Bandeja, DPI, permisos y autoinicio
│   └── probe/                Diagnóstico en consola
├── assets/                   Recursos gráficos de la aplicación
├── tests/                    Pruebas automatizadas
├── installer/                Instalador y scripts
└── artifacts/                Resultados compilados (generados)
```

Los objetivos de compilación serán una biblioteca estática `HwWidgetsCore`, el ejecutable gráfico `HwWidgets.exe`, la consola `HwWidgetsProbe.exe` y las pruebas. La dependencia del núcleo respecto de la interfaz gráfica quedará eliminada por diseño. El ejecutable distribuido podrá integrar el núcleo mediante enlace estático.

Se utilizarán modelos y proveedores en C++ con valores opcionales para métricas no disponibles, razones de error explícitas, gestión automática de recursos (RAII) y un hilo de monitorización que publique instantáneas a la interfaz. El hilo gráfico procesará únicamente las actualizaciones necesarias. Se conservará la posibilidad de desactivar FPS para liberar su sesión de captura.

## 3. Orden de migración

Cada fase dejará un resultado compilable y verificable. Se documentarán los resultados antes de avanzar, incluida cualquier limitación de hardware.

### Fase 0 — Prueba de viabilidad y entorno

- Crear la configuración mínima de CMake para Win32 x64 con compilaciones Debug y Release, y ejecutar una compilación de prueba.
- Medir la aplicación C# existente con la misma configuración, cuando sea posible, para establecer la línea base.
- Inspeccionar la disponibilidad de ADLX en el controlador Radeon y el SDK Ryzen Master, incluidos requisitos de ejecución y condiciones de distribución.
- Crear una prueba de concepto en consola para comprobar una lectura real de temperatura del Ryzen 7 5800X y la telemetría de la Radeon RX 9070 XT.
- Registrar si las lecturas AMD provienen del SDK del fabricante sin PawnIO y si el SDK requiere algún otro controlador o servicio.
- Comparar los valores obtenidos con la aplicación anterior y las herramientas del fabricante. Ejecutar las lecturas por separado cuando dos herramientas accedan a los mismos sensores.

**Resultado:** entorno de compilación confirmado y decisión fundamentada sobre los proveedores AMD y las dependencias necesarias. Se podrá continuar con las demás métricas si la temperatura de CPU exige un proveedor alternativo, dejando constancia del motivo.

### Fase 1 — Núcleo C++ y pruebas

Portar los comportamientos de `HwWidgets.Core` que son independientes de las bibliotecas de hardware.

- Modelos de métricas, validación y normalización de valores y unidades.
- Historial de 60 segundos con almacenamiento acotado.
- Evaluación de umbrales con histéresis.
- Configuración JSON con valores por defecto, recuperación de archivos dañados y escritura consistente ante fallos.
- Registro de errores con rotación y limitación de repeticiones.
- Motor de lectura en segundo plano, intervalos independientes, reinicialización al despertar y cierre limpio.
- Proveedor de datos simulados para modo demo y pruebas.

**Resultado:** biblioteca `HwWidgetsCore` funcional y pruebas de la lógica sin requerir hardware específico.

### Fase 2 — Proveedores reales de sensores y diagnóstico

- CPU y RAM mediante APIs de Windows.
- Enumeración de adaptadores y selección persistente de GPU; priorizar la dedicada.
- ADLX para la Radeon, activando su biblioteca únicamente en equipos compatibles.
- Proveedor Ryzen Master para CPU AMD según la validación de la fase 0.
- Implementar los proveedores alternativos compatibles con NVIDIA e Intel.
- Integrar el acceso de lectura a PawnIO para las métricas que lo necesiten. Validar los módulos oficiales y los permisos requeridos.
- Mostrar por métrica la fuente, el valor, la hora y el motivo de indisponibilidad. Incluir estas lecturas en `HwWidgetsProbe.exe`.
- Comprobar los escenarios con GPU integrada, dedicada y múltiples adaptadores cuando el hardware esté disponible.

**Resultado:** consola de diagnóstico con métricas reales y selección automática de proveedores. El soporte que no pueda probarse físicamente se comprobará con datos simulados y se identificará como pendiente de validación en hardware real.

### Fase 3 — Medición de FPS

- Evaluar el uso de las APIs nativas ETW y de la biblioteca de análisis de PresentMon para cubrir los eventos necesarios, valorando precisión y huella de distribución.
- Portar la detección de juegos, ventanas en primer plano y seguimiento de procesos.
- Mantener una ventana de medición temporal acotada, evitar contabilizar dos veces la presentación de un fotograma y eliminar procesos inactivos.
- Activar la captura únicamente cuando sea útil y detener sus sesiones limpiamente.
- Comprobar DirectX y Vulkan en juegos disponibles y distinguir la ausencia de juego de un error de captura.

**Resultado:** FPS correctos para los juegos probados, sin inyección de código y con comportamiento controlado cuando faltan permisos.

### Fase 4 — Interfaz gráfica nativa AMD

- Implementar ventana de administración con Win32, Direct2D y DirectWrite siguiendo el concepto visual aprobado.
- Construir navegación Resumen, Widgets, Sensores y Ajustes.
- Mostrar identificación de CPU y GPU, seis tarjetas de métricas y gráficas de 60 segundos.
- Implementar widgets compactos e independientes, arrastre, ajuste a bordes, tamaños, opacidad y bloqueo.
- Implementar capas de ventana, paso de clics, DPI por monitor y recuperación de posiciones.
- Añadir temas claro, oscuro y del sistema manteniendo el tema AMD como diseño de referencia.
- Usar el modo demo para validar la presentación y después conectar los proveedores reales.
- Medir el coste del renderizado con actualización de datos normal y durante un juego. Liberar o suspender el trabajo gráfico innecesario cuando la ventana principal esté cerrada.

**Resultado:** interfaz gráfica funcional y aceptada visualmente, conectada al núcleo nativo y con controles de widgets completos.

### Fase 5 — Integración con Windows y primer arranque

- Integrar bandeja del sistema, instancia única, cierre seguro e inicio con Windows desde una ubicación protegida.
- Implementar un asistente de primer arranque basado en los resultados de los proveedores de sensores.
- Si una métrica requiere PawnIO y no está disponible, ofrecer instalación, continuar o decidir más tarde.
- Adaptar el [script existente de instalación PawnIO](../installer/install-pawnio.ps1), incorporándolo a la distribución C++ y verificando el archivo oficial y sus resultados.
- Manejar cancelación, errores de red, instalación existente, necesidad de reinicio y diagnóstico tras la instalación. Evitar solicitar el controlador repetidamente si el usuario lo ha rechazado.
- Mantener el proceso de interfaz con permisos ordinarios cuando sea posible. Determinar durante las pruebas qué operaciones concretas necesitan elevación y cómo aislarlas.
- Migrar las preferencias de la versión C# mediante una lectura e importación a una configuración propia de C++ con recuperación de errores. Comprobar el comportamiento al ejecutar ambas versiones durante el desarrollo.

**Resultado:** aplicación utilizable diariamente, instalación opcional de dependencias con consentimiento, persistencia de ajustes y funcionamiento tras reiniciar Windows.

### Fase 6 — Optimización, publicación y revisión final

- Generar el ejecutable Release, eliminar símbolos de depuración de los archivos distribuidos y evaluar el enlace estático del runtime C++.
- Medir CPU, RAM, crecimiento de memoria, tiempo de arranque, tamaño y coste durante juegos.
- Optimizar consultas de sensores, número de asignaciones, redibujados, captura ETW y carga de módulos según los resultados.
- Crear versión portable e instalador Inno Setup, incorporando exclusivamente los componentes necesarios y respetando sus condiciones de distribución.
- Probar primera instalación, actualización, desinstalación, preferencias y dependencias opcionales. Un controlador compartido instalado por el usuario debe mantenerse disponible para otros programas tras desinstalar HwWidgets.
- Preparar instrucciones de compilación y diagnóstico. Registrar resultados reales y las limitaciones de compatibilidad que permanezcan abiertas.

**Resultado:** dos distribuciones listas para el uso, con las métricas de las pruebas finales registradas.

## 4. Correspondencia con el código C# existente

| Código actual | Destino previsto en C++ |
|---|---|
| `Core/Metrics` | `core/metrics`, modelos, historial, formato y alertas |
| `Core/Sensors` | `core/sensors`, selección de fuentes, lectura y recuperación |
| `Core/Frames` | `core/frames`, captura de FPS y detección de juegos |
| `Core/Configuration`, `Core/Logging` | `core/config`, `core/logging` |
| `Core/Layout` | `app/ui`, geometría y recuperación de ventanas |
| `App/Views`, `App/ViewModels`, `App/Theming`, `App/Controls` | `app/ui`, presentación y estado de interfaz |
| `App/Interop`, `App/Services` | `app/windows` y coordinación de aplicación |
| `HwWidgets.Probe` | `probe`, diagnóstico de sensores y FPS |
| `HwWidgets.Tests` | `tests`, casos de regresión equivalentes |
| `installer` | `installer`, publicación nativa y configuración de dependencias |

Habrá que adaptar las partes que dependen de WPF, MVVM, LibreHardwareMonitor y TraceEvent a las interfaces nativas. Se aprovecharán los algoritmos, contratos y resultados esperados que ya existen en C#.

## 5. Criterios de aceptación y medición

| Área | Comprobación |
|---|---|
| Hardware AMD | CPU, temperaturas, RAM y GPU con valores plausibles y fuente de cada sensor identificada |
| Compatibilidad | Proveedores disponibles detectados de forma dinámica y degradación controlada a `N/D` |
| FPS | Comparación con una herramienta de referencia en juegos disponibles |
| GUI | Coincidencia con el concepto visual y funcionamiento de todas las opciones esenciales |
| Consumo de CPU | Objetivo inferior al 0,2 % medio del equipo en reposo, medido durante al menos 5 minutos |
| Memoria | Objetivo inferior a 25 MB con widgets visibles; registrar memoria residente y privada, y medir su evolución durante una hora |
| Tamaño portable | Objetivo inferior a 10 MB para la distribución base completa |
| Tamaño de instalador | Objetivo inferior a 5 MB para el instalador base |
| Instalación | Instalación, actualización, primer arranque y desinstalación probados |
| Ajustes | Preferencias y posiciones se mantienen al reiniciar, con recuperación de datos corruptos |

Las mediciones comparativas de la versión C# y la versión C++ deberán usar intervalos de actualización, métricas activadas y condiciones de prueba equivalentes. Los objetivos son metas y podrán ajustarse con base en los resultados y las dependencias reales.

## 6. Próximo paso

Comenzar por la fase 0. El mayor punto por resolver es la lectura de temperatura del Ryzen 7 5800X mediante el SDK de AMD, ya que determina la posibilidad de utilizar HwWidgets en la plataforma de referencia sin PawnIO. La compilación inicial, los requisitos de ADLX y la lectura básica de CPU y RAM completarán la primera prueba funcional.
