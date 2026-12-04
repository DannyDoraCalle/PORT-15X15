/* bin2c.c - convierte archivos binarios en arreglos C para incrustarlos.
 * uso: bin2c salida.c  simbolo1 archivo1  [simbolo2 archivo2 ...] */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    FILE *out;
    int i;
    if (argc < 4 || (argc - 2) % 2) {
        fprintf(stderr, "uso: %s salida.c simbolo archivo [simbolo archivo ...]\n", argv[0]);
        return 1;
    }
    out = fopen(argv[1], "w");
    if (!out) { perror(argv[1]); return 1; }
    fprintf(out, "/* Generado por tools/bin2c - datos originales de 15 x 15 (NIKITA Ltd., 1996) */\n");
    fprintf(out, "#include <stddef.h>\n\n");
    for (i = 2; i + 1 < argc; i += 2) {
        FILE *in = fopen(argv[i + 1], "rb");
        long n = 0;
        int c;
        if (!in) { perror(argv[i + 1]); return 1; }
        fprintf(out, "const unsigned char %s[] = {", argv[i]);
        while ((c = fgetc(in)) != EOF) {
            if (n % 20 == 0) fprintf(out, "\n");
            fprintf(out, "%d,", c);
            n++;
        }
        fprintf(out, "\n};\nconst size_t %s_size = %ld;\n\n", argv[i], n);
        fclose(in);
    }
    fclose(out);
    return 0;
}
