(* plc-rte debugger demo application *)

(* External hand-written C function (implemented in fastfunc.c): declared
 * without a body, so iec2c emits only its prototype and the linker resolves
 * the call against the instrumented user C module. *)
FUNCTION scale_value : INT
VAR_INPUT
    value : INT;
    gain  : INT;
END_VAR
END_FUNCTION

FUNCTION_BLOCK counter_fb
VAR_INPUT
    enable : BOOL;
END_VAR
VAR_OUTPUT
    value  : INT;
END_VAR
VAR
    internal : INT := 0;
END_VAR
    IF enable THEN
        internal := internal + 1;
        value := internal MOD 1000;
    ELSE
        value := 0;
    END_IF;
END_FUNCTION_BLOCK

PROGRAM main_program
VAR_INPUT
    enable : BOOL;
END_VAR
VAR_OUTPUT
    q0 : INT;
END_VAR
VAR
    q0_loc AT %QW0 : INT;
END_VAR
VAR
    counter  : counter_fb;
    setpoint : INT := 40;
    temp     : INT := 0;
    cycle    : INT := 0;
END_VAR
    counter(enable := enable);
    temp := scale_value(counter.value, 200);
    IF temp > setpoint THEN
        temp := setpoint;
    END_IF;
    cycle := cycle + 1;
    q0 := temp;
    q0_loc := temp;
END_PROGRAM

CONFIGURATION config
    RESOURCE res ON PLC
        TASK task0(INTERVAL := T#20ms, PRIORITY := 0);
        PROGRAM main WITH task0 : main_program;
    END_RESOURCE
END_CONFIGURATION
