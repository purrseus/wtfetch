#ifndef NOVAFETCH_ASCII_ART_H
#define NOVAFETCH_ASCII_ART_H

/* Flower ASCII art, transcribed from the reference screenshot by
 * pixel-analyzing each row's glyph columns, so column positions
 * reflect the original layout. */

static const char *FLOWER_ART[] = {
    "                         :",
    "                        +#-           :-",
    "            -.        +**##*.       =##-",
    "          .*##      +######*#*+   +####+",
    "          *###**-  *##*-  =**## .*#*+*#*#:",
    "          **#*=*#*-##*.:**- =** -.=:#####",
    "          =###*:...**.:*#*#+ -..+*-+####*:",
    "    :     *###+:+**:  *+. :-.+###*.+####.     -",
    "    **:     **#+ =+  .        .*::.+#*+. .=*##-",
    "   .###*#*= +#=.+.       -*    .=:= -.+######*",
    "    ###*#*+*+..=##+    +##*+    .**.=*++####*:",
    "    =#####*+-..+*### -*#####*: *##* -+**###*.",
    "     =*#####*:.*###  *##########=**-:=**#*:",
    "       =#####*=. =** +#######+.*+:*****=",
    "           .+#**+=. :+*******:+.     =*#*#-",
    "          -*##*::+##*::=+- .+=. +########*#*-",
    "         **####**#* =###*#+ -##* :*#####*##*#+",
    "       .*########*##*#####*-.*##:",
    "       *#*##*##*#*- -#####+=*#*",
    "                      =*####**+",
    "                        .+#*+",
    "                           :",
    "",
};

#define FLOWER_LINES ((int)(sizeof(FLOWER_ART) / sizeof(FLOWER_ART[0])))
#define FLOWER_WIDTH 50

#endif
