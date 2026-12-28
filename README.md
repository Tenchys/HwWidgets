# HwWidgets 1.0.0 C++

Monitor de hardware nativo para Windows x64, diseñado en C++20 con Win32, Direct2D y DirectWrite.

## Compilación

Requiere MSVC x64, CMake, Ninja y Windows SDK. Para habilitar las métricas de AMD Radeon, colocar el SDK original ADLX v1.5 en `dependencies/adlx/SDK` (incluyendo las cabeceras `Include`). La versión y las fuentes de las dependencias están documentadas en `third_party/NOTICES.txt`.

Desde PowerShell en la carpeta de este proyecto:

```powershell
.\installer\build.ps1 -PortableOnly
```

Para preparar también el instalador, instalar Inno Setup 6 y ejecutar:

```powershell
.\installer\build.ps1
```

El script compila Release, ejecuta las pruebas y genera los artefactos en `artifacts/`.

## Ejecución y diagnóstico

```powershell
.\artifacts\portable-1.0.0\HwWidgets.exe
.\artifacts\portable-1.0.0\HwWidgets.exe --demo
.\artifacts\portable-1.0.0\HwWidgetsProbe.exe
```

El modo demo utiliza valores simulados. La consola informa de los proveedores y de los motivos de las lecturas no disponibles. La temperatura de CPU mediante PawnIO requiere que el controlador esté instalado y permita el acceso de lectura. El modo de CPU AMD sin PawnIO se encuentra en validación.

Las configuraciones C++ se guardan en `%AppData%\HwWidgets-Cplus\settings.json`, con importación inicial de la configuración de C# cuando exista. Los registros se encuentran en `%LocalAppData%\HwWidgets-Cplus\logs`.

## Flujo de promoción

Los cambios se integran mediante PR de `feature/*` a `testing` y después mediante PR de `testing` a `master`. El workflow `Promotion source` comprueba que el origen de cada PR hacia `master` sea `testing` del repositorio `Tenchys/HwWidgets` (ID `1514359237`). El check `promotion-source-testing` debe configurarse como obligatorio en la protección de `master` para exigirlo al fusionar.

Los checks de GitHub se asocian a un SHA de commit. Un mismo SHA puede aparecer en varias ramas o PR, por lo que un check obligatorio por sí solo no garantiza de forma absoluta la identidad del PR de origen. Para una garantía estricta, la promoción debe validarse también en el momento de la fusión mediante un mecanismo que compruebe el PR concreto.

Además, un PR puede modificar el propio workflow `pull_request` y falsificar el resultado del check. Para protegerse frente a modificaciones maliciosas, se requiere una autoridad exclusiva de fusión, como una GitHub App que valide el repositorio y la rama de origen del PR concreto antes de fusionarlo. La protección de `master` debe impedir las fusiones y los cambios directos que eludan esa autoridad.

## Documentación

- [Decisiones](mds/desiciones.md)
- [Plan de migración](mds/plan-migracion.md)
- [Diseño visual de referencia](mds/concepto-gui-amd.png)
