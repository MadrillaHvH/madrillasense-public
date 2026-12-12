cheat specifics:

files:				snake_case/lowercase
classes & functions: 		PascalCase
members & locals & globals: 	camelCase
structs:			PascalCase with _t postfix
enums:				UPPER_CASE with a type specifier
constants:			UPPER_CASE

rebuilt functionality and certain utilities follow similar naming to their original counterparts or fitting names
game specifics: anything that directly targets a game specific thing will copy the name, ignoring cheat specific naming conventions

bracket usage:
early returns/continues have no brackets unless its at the end of the loop e.g.
if (someCondition)
	return;

for (int i = 0; i < 10; i++) {
	if (someCondition)
		continue;

	if (someCondition) {
		SomeFunction();
	}

	if (someCondition) {
		break;
	}
}

the bracketless exemption ONLY applies to return/continue/break statements - any other single-statement
if body (assignments, arithmetic, calls) still gets brackets e.g.
if (someCondition) {
	value += otherValue;
}

loop bodies always get brackets too, even single-statement ones e.g.
for (int i = 0; i < 3; i++) {
	values[i] = i;
}

namespaces are never opened in .cpp files, definitions use qualified names instead e.g.
void Feature::Function() {}

utility/helper functions live in the feature's header file, and are __forceinline when small enough
file-local static functions are never used - declare the helper in the feature's namespace instead
never use using declarations or using directives - qualify names instead
global constants and structs are never declared in cpp files - they live in the feature's header file inside its namespace

comments are rare exceptions - the default is no comment at all. most functions should have none
the only acceptable comment is a single short lowercase line stating a fact you cannot derive from the
code that changes how you would write it (e.g. an engine-imposed ordering or naming scheme). never
explain what the code does, why a call happens, the rationale behind an approach, or document
architecture/history - not in cpp files, not in headers, not above constants
no leftover debug prints/diagnostics in committed code
values that come from cvars are read through the ACCESS_CVAR macro, never hardcoded duplicates
never write custom cvar lookup helpers (pCVar->FindVar wrappers), ACCESS_CVAR is the only way
never permanently mutate convar values, hook the code that consumes them instead
casts are c++ style (static_cast, reinterpret_cast, etc), no c-style casts

EVERY string literal is wrapped in the _() obfuscation macro, no exceptions - this includes paths,
entity key names, classnames, format strings and single characters

features never call hook handlers directly - if the engine interface exposes the function, call through
it (e.g. pPrediction->CheckMovingGround) and let byte-patch hooks intercept transparently, features don't
include hooks.hpp