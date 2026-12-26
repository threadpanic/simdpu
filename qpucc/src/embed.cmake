# Writes run.h and run.c into a C string, because qpucc puts the simulated machine
# into every program it makes.
file(READ ${SOURCE}/run.h header)
file(READ ${SOURCE}/run.c body)
string(REPLACE "#include \"run.h\"\n" "" body "${body}")
set(text "${header}${body}")
string(REPLACE "\\" "\\\\" text "${text}")
string(REPLACE "\"" "\\\"" text "${text}")
string(REPLACE "\n" "\\n\"\n    \"" text "${text}")
file(WRITE ${OUTPUT} "extern const char machine_text[];\nconst char machine_text[] =\n    \"${text}\";\n")
