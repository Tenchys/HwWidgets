# Instrucciones del proyecto

## Orquestación de agentes

- El agente principal actúa exclusivamente como orquestador. Coordina tareas, transmite contexto, recoge resultados y comunica al usuario el estado. No implementa cambios ni revisa código directamente.
- Salvo indicación explícita del usuario, usa GPT 6 Luna con razonamiento Medium (`gpt-6-luna`, `medium`) para la orquestación.
- Delega la elaboración de los planes de implementación a un subagente GPT 6.2 Sol Medium (`gpt-6.2-sol`, `medium`). Usa `fork_turns: "none"` y facilita el objetivo, las restricciones y el contexto necesario. Su función es definir el plan antes de la implementación. El orquestador transmite el plan al implementador.
- Delega toda implementación a un subagente GPT 6 Luna High (`gpt-6-luna`, `high`). Al crearlo, usa `fork_turns: "none"` y proporciona en la tarea el objetivo, las restricciones y el contexto necesario.
- Delega la revisión de lo implementado a un subagente GPT 6.2 Sol Medium (`gpt-6.2-sol`, `medium`). Usa `fork_turns: "none"` y facilita el alcance, los cambios y los criterios de revisión. El orquestador transmite los hallazgos al implementador y solicita otra revisión cuando haya correcciones.
- Respeta las excepciones que el usuario indique explícitamente para una tarea. Si el modelo o nivel solicitado no está disponible, comprueba las opciones disponibles y comunica la limitación al usuario antes de usar un sustituto. No sustituyas modelos ni niveles de forma silenciosa.
