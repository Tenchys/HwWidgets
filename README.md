# HwWidgets 2.0 C++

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
.\artifacts\portable-2.0.2\HwWidgets.exe
.\artifacts\portable-2.0.2\HwWidgets.exe --demo
.\artifacts\portable-2.0.2\HwWidgetsProbe.exe
```

El modo demo utiliza valores simulados. La consola informa de los proveedores y de los motivos de las lecturas no disponibles. La temperatura de CPU mediante PawnIO requiere que el controlador esté instalado y permita el acceso de lectura. El modo de CPU AMD sin PawnIO se encuentra en validación.

Las configuraciones C++ se guardan en `%AppData%\HwWidgets-Cplus\settings.json`, con importación inicial de la configuración de C# cuando exista. Los registros se encuentran en `%LocalAppData%\HwWidgets-Cplus\logs`.

## Documentación

- [Decisiones](mds/desiciones.md)
- [Plan de migración](mds/plan-migracion.md)
- [Diseño visual de referencia](mds/concepto-gui-amd.png)
