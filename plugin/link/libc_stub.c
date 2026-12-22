/* link only: in the car these functions come from the head unit's real libc.so.3 */
void* malloc(unsigned n){return 0;} void free(void* p){} void* memset(void* d,int c,unsigned n){return d;}
void* memcpy(void* d,const void* s,unsigned n){return d;} unsigned strlen(const char* s){return 0;}
int strncmp(const char* a,const char* b,unsigned n){return 0;} int snprintf(char* b,unsigned n,const char* f,...){return 0;}
int vsnprintf(char* b,unsigned n,const char* f,__builtin_va_list a){return 0;} void* fopen(const char* p,const char* m){return 0;}
int fclose(void* f){return 0;} int fprintf(void* f,const char* x,...){return 0;}
int open(const char* p,int o,...){return 0;} int read(int fd,void* b,unsigned n){return 0;} int close(int fd){return 0;}
int access(const char* p,int m){return 0;} int unlink(const char* p){return 0;} int mkdir(const char* p,unsigned m){return 0;}
void* opendir(const char* p){return 0;} void* readdir(void* d){return 0;} int closedir(void* d){return 0;}
long time(long* t){return 0;} void* localtime_r(const long* t,void* r){return 0;} int clock_gettime(int c,void* t){return 0;}
void* dlsym(void* h,const char* s){return 0;} int getpid(void){return 0;} char** environ = 0;
int system(const char* c){return 0;} int getuid(void){return 0;} int geteuid(void){return 0;}
/* Car Image Plus: also these (all in libc.so.3 of QNX 6.5) */
int spawn(const char* p,int n,const int* m,const void* i,char* const* a,char* const* e){return 0;}
int sigfillset(void* s){return 0;} int chmod(const char* p,unsigned m){return 0;}
int write(int fd,const void* b,unsigned n){return 0;} int rename(const char* a,const char* b){return 0;}
