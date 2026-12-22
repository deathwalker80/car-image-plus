/* Link-time stub only: the symbol names and the SONAME libc.so.3 for the linker. Nothing of this file is in the
 * program: in the car the functions come from the head unit's own libc.so.3 (as dme-most and nbt-aa-tile). */
void _init_libc(void){} void exit(int c){for(;;);}
int open(const char*p,int f,...){return 0;} int read(int f,void*b,unsigned n){return 0;} int write(int f,const void*b,unsigned n){return 0;}
int close(int f){return 0;} int fsync(int f){return 0;} int rename(const char*a,const char*b){return 0;} int unlink(const char*p){return 0;}
int mkdir(const char*p,unsigned m){return 0;} int access(const char*p,int m){return 0;}
void* opendir(const char*p){return 0;} void* readdir(void*d){return 0;} int closedir(void*d){return 0;}
int snprintf(char*b,unsigned n,const char*f,...){return 0;} int vsnprintf(char*b,unsigned n,const char*f,__builtin_va_list a){return 0;}
unsigned strlen(const char*s){return 0;} int spawnv(int m,const char*p,char*const a[]){return 0;}
void sync(void){} int getpid(void){return 0;}
long time(long*t){return 0;} void* localtime_r(const long*t,void*r){return 0;}
void* malloc(unsigned n){return 0;} void free(void*p){} void* memcpy(void*d,const void*s,unsigned n){return d;} void* memset(void*d,int c,unsigned n){return d;}
