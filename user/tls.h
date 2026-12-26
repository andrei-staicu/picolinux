int tls_open(int fd, const char *line, const char *host, int check); const char *tls_why(void); int tls_on(void); void tls_close(void);
int tls_say(const char *d, u32 n); long tls_hear(char *d, u32 n);
long hear(int fd, char *b, u32 n, const char *line); int say(int fd, const char *b, u32 n);	/* net.c */
int dial(const char *host, const char *port, char *line);
u32 to64(char *o, const u8 *d, u32 n);	/* sshc.c */
