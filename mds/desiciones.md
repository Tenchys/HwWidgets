# Decisiones de HwWidgets 2.0

Este documento es la fuente de referencia para el desarrollo de `HwWidgetC++`. Aquí se registrarán las decisiones de arquitectura, tecnología, funcionalidades, distribución y sus cambios posteriores.

Cuando se acuerde un cambio, se actualizará la decisión correspondiente y se añadirá una entrada al historial. Las validaciones pendientes se actualizarán con sus resultados reales.

El [plan de migración a C++](plan-migracion.md) recoge las fases de implementación, la estructura de código prevista y sus criterios de aceptación.

## Objetivo del proyecto

Desarrollar una versión nativa de HwWidgets para Windows x64, optimizada para permanecer en ejecución mientras se usa el equipo o se juega. Se conservarán las funcionalidades de la versión original en C# y se reducirá el consumo de recursos, el tamaño de distribución y los requisitos de instalación.

La configuración de hardware prioritaria es una plataforma AMD completa, con procesador AMD Ryzen, chipset AMD y GPU AMD Radeon. El equipo de referencia detectado en los diagnósticos existentes tiene un AMD Ryzen 7 5800X y una AMD Radeon RX 9070 XT.

Se mantendrá la compatibilidad con procesadores y tarjetas gráficas de otros fabricantes mediante sus interfaces disponibles y proveedores complementarios de sensores.

## Arquitectura y tecnologías

| Componente | Decisión |
|---|---|
| Lenguaje | C++ moderno (C++20 o C++23) |
| Plataforma | Windows x64, aplicación nativa |
| Interfaz gráfica | Win32, Direct2D y DirectWrite |
| Compilación | CMake y MSVC |
| Configuración | JSON local |
| Instalador | Inno Setup |
| Diagnóstico | Herramienta de consola para comprobar sensores y rendimiento |

La arquitectura tendrá módulos separados para interfaz gráfica, lectura de sensores, medición de FPS, configuración e integración con Windows. Los proveedores de sensores se seleccionarán dinámicamente según el hardware y las métricas disponibles.

## Lectura de hardware

| Métrica | Proveedor previsto |
|---|---|
| Uso de CPU | API Win32 `GetSystemTimes` o contadores equivalentes |
| Uso de RAM | API Win32 `GlobalMemoryStatusEx` |
| Temperatura de CPU AMD | AMD Ryzen Master Monitoring SDK, sujeto a validación |
| Uso y temperatura de GPU AMD | AMD ADLX SDK |
| Uso y temperatura de GPU NVIDIA | NVIDIA NVAPI / NVML |
| Uso y temperatura de GPU Intel | Intel Graphics Control Library (IGCL) |
| Temperatura de CPU adicional | PawnIO mediante los módulos compatibles |
| FPS de juegos | Event Tracing for Windows (ETW), evaluando la integración de PresentMon |

El SDK de AMD será la primera opción para las métricas que pueda proporcionar. En cualquier plataforma, las métricas que sigan sin estar disponibles podrán recurrir a PawnIO cuando exista un módulo compatible. Si una lectura falla, el resto de las métricas seguirá funcionando y el widget mostrará `N/D` con el motivo correspondiente.

### PawnIO y primer arranque

PawnIO será una dependencia opcional, solicitada cuando resulte necesaria para obtener las métricas requeridas.

1. Detectar la CPU, las GPU y el chipset.
2. Intentar leer las métricas mediante los proveedores oficiales disponibles.
3. Comprobar si PawnIO está instalado y si permite acceder a los sensores requeridos.
4. Si es necesario instalarlo, ofrecer al usuario un diálogo con la opción de aceptar o rechazar.
5. Si acepta, descargar el instalador oficial, comprobar su integridad y ejecutarlo con elevación de privilegios.
6. Gestionar el resultado, incluido un posible reinicio de Windows, y reinicializar los sensores cuando corresponda.
7. Guardar la preferencia del usuario y permitir instalar PawnIO posteriormente desde Ajustes.

Se utilizará exclusivamente la distribución oficial de PawnIO. Se mantendrá la protección de Windows activa y se evitarán controladores vulnerables como WinRing0. El acceso a los sensores utilizará módulos compatibles de PawnIO para lectura de hardware.

El script de instalación se encuentra en [`installer/install-pawnio.ps1`](../installer/install-pawnio.ps1) de este proyecto. Descarga PawnIO 2.2.0 desde su distribución oficial, comprueba el SHA-256 publicado, solicita elevación y ejecuta la instalación silenciosa. La comprobación de una instalación existente funciona en el equipo de referencia. La ejecución de una instalación nueva queda pendiente de una prueba con el controlador ausente.

## Dirección visual de la interfaz (GUI)

La aplicación tendrá una estética inspirada en la identidad visual de AMD Ryzen y Radeon, con un acabado sobrio, elegante y profesional. HwWidgets conservará su identidad propia y mostrará las marcas de hardware detectadas en el contexto de sus dispositivos.

- Tema oscuro predominante, con fondos negro carbón y gris grafito, texto blanco y acentos en rojo AMD.
- Tipografía legible, cifras grandes y tabulares, iconografía sencilla, bordes finos y esquinas discretamente redondeadas.
- Ventana de administración con las secciones Resumen, Widgets, Sensores y Ajustes. El resumen mostrará el modelo de CPU, el modelo de GPU y las seis métricas en tarjetas con gráficas de 60 segundos.
- Widgets flotantes compactos, transparentes y coherentes con el diseño de la ventana principal.
- Uso moderado de acentos de color y efectos visuales, con renderizado nativo eficiente mediante Direct2D y DirectWrite.
- Personalización del tema y del color de acento, manteniendo disponibles las opciones de accesibilidad y legibilidad.

**Referencia visual aprobada**

![Concepto de interfaz de HwWidgets 2.0](concepto-gui-amd.png)

Esta imagen generada ilustra la composición y dirección visual que el usuario ha aprobado para la GUI. Las lecturas son de ejemplo. Los detalles de implementación se ajustarán y validarán respetando esta referencia.

**Render de la interfaz nativa (v2.0.2)**

![Ventana principal implementada en Direct2D](gui-native-preview.png)

![Panel flotante compacto implementado en Direct2D](widget-native-preview.png)

Las dos imágenes se obtuvieron renderizando el código C++ de la aplicación en superficies WIC fuera de pantalla, con datos simulados. La versión 2.0.2 reproduce la composición aprobada con un marco superior rojo, barra lateral con iconos, identificación visual Ryzen/Radeon, tarjetas grafito con iconos y gráficas rojas legibles y un panel flotante con controles de fijación y ocultación. Se añade un icono propio de HwWidgets en color rojo, visible en la barra de título y la bandeja del sistema.

## Funcionalidades que conservar

- Panel compacto y widgets independientes para CPU, RAM, GPU, temperaturas y FPS.
- Gráficas con historial de 60 segundos.
- Posiciones persistentes, ajuste a bordes, soporte multimonitor y DPI por monitor.
- Ventanas flotantes, transparencia, escalado, bloqueo y paso de clics.
- Tema claro, oscuro y del sistema, color de acento y alertas configurables.
- Selección de GPU y de métricas visibles.
- Intervalos de actualización configurables, con ritmo propio para FPS.
- Icono en la bandeja, menú contextual, ajustes, instancia única e inicio con Windows.
- Modo demostración, registros locales y recuperación tras suspensión.

## Optimización y distribución

- Utilizar compilación Release y evaluar el enlace estático de las bibliotecas de ejecución que lo permitan.
- Mantener un ejecutable y un instalador pequeños, sin incluir el entorno de ejecución .NET.
- Cargar las bibliotecas de hardware necesarias según el equipo detectado.
- Limitar las consultas de sensores, redibujados y asignaciones de memoria.
- Utilizar buffers circulares para el historial de métricas.
- Medir los FPS mediante ETW sin inyección de código en juegos.
- Mantener la versión portable y la versión instalable.
- Instalar componentes adicionales únicamente cuando sean necesarios y el usuario acepte.

### Objetivos de rendimiento

Estos valores son metas de desarrollo que se comprobarán con una compilación completa y mediciones reproducibles.

| Indicador | Objetivo |
|---|---:|
| Memoria en funcionamiento normal | Menos de 25 MB |
| Consumo medio de CPU en reposo | Menos de 0,2 % |
| Tamaño del ejecutable portable | Menos de 10 MB |
| Tamaño del instalador base | Menos de 5 MB |

## Validaciones pendientes

- Comprobar la disponibilidad, compatibilidad, requisitos y condiciones de redistribución de Ryzen Master Monitoring SDK en el Ryzen 7 5800X.
- Medir y verificar las lecturas del SDK ADLX en la Radeon RX 9070 XT.
- Confirmar si la temperatura de CPU AMD está disponible sin PawnIO en el equipo de referencia.
- Validar la instalación, detección del controlador y recuperación de sensores mediante el flujo del primer arranque.
- Definir y probar la compatibilidad con hardware Intel y NVIDIA.
- Comparar precisión, CPU, memoria, tiempos de arranque y tamaño de distribución con HwWidgets 0.1.1.

## Referencias técnicas

- [AMD Ryzen Master Monitoring SDK](https://www.amd.com/en/developer/ryzen-master-monitoring-sdk.html)
- [AMD ADLX SDK](https://gpuopen.com/adlx/)
- [NVIDIA NVML](https://developer.nvidia.com/management-library-nvml)
- [Intel Graphics Control Library](https://github.com/intel/drivers.gpu.control-library)
- [Intel PresentMon](https://github.com/GameTechDev/PresentMon)
- [PawnIO](https://pawnio.eu/)
- [Distribución oficial de PawnIO](https://github.com/namazso/PawnIO.Setup/releases)

## Historial de decisiones

| Revisión | Cambio acordado |
|---|---|
| 001 | Crear HwWidgets 2.0 en C++ nativo de 64 bits, orientado a reducir consumo y tamaño. |
| 002 | Priorizar plataformas AMD completas y mantener proveedores para otros fabricantes. |
| 003 | Hacer PawnIO opcional y solicitar su instalación solamente cuando sea necesaria, durante el primer arranque o desde Ajustes. |
| 004 | Crear `HwWidgetC++/mds/desiciones.md` como documento de referencia y registro de cambios del nuevo proyecto. |
| 005 | Incorporar una GUI de estética AMD, sobria y elegante, con panel de administración y widgets flotantes. Guardar el concepto visual de referencia en `mds/concepto-gui-amd.png`. |
| 006 | Aprobar el concepto visual AMD como referencia de implementación de la GUI y preparar el plan de migración por fases en `mds/plan-migracion.md`. |
| 007 | Actualizar la detección de juegos en la versión 2.0.1. Reconocer League of Legends en cualquier modo de ventana por su ejecutable o título, incluir las bibliotecas Riot y juegos registrados en Windows, excluir los clientes y launchers y mantener la lectura del juego aunque pierda el foco. |
| 008 | Revisar la interfaz en la versión 2.0.2 para acercarla al concepto visual AMD aprobado. Incorporar marco, iconografía, tarjetas, controles del widget y el render de comprobación del núcleo gráfico nativo. |

| 009 | Trasladar el proyecto C++ a E:\DEVEL\HwWidgetC++ y mantenerlo en un repositorio Git local independiente. El SDK ADLX, las compilaciones y los paquetes se conservan localmente fuera del control de versiones. |

### Validación de FPS de la revisión 007

En el equipo de prueba se observó League of Legends en ejecución y una instancia de HwWidgets con la sesión ETW iniciada. El registro de la versión 2.0.0 mostraba `Sin juego activo`. Se identificó que el clasificador nativo carecía de la detección de Riot Games y de la alternativa por nombre de proceso cuando el juego restringe el acceso a su ruta. La versión 2.0.1 añade ambos casos y distingue un juego reconocido que no proporciona eventos de presentación de la ausencia de juego activo.

Se incorporaron pruebas automáticas para el juego en ventana, el proceso con ruta inaccesible, el título del juego, la exclusión de los clientes y launchers, los juegos registrados en Windows y la exclusión de navegadores. La validación de FPS durante una partida real con la versión actualizada está pendiente.
