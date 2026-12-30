#ifndef DUNIT_LOCAL_PACKET_H
#define DUNIT_LOCAL_PACKET_H
#include <sys/socket.h>
#include <sys/un.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include "syscall.h"
#define DUNIT_LOCAL_PACKET_OP 122
#define DUNIT_LOCAL_PACKET_MAX 4096
#define DUNIT_LOCAL_PACKET_IOV_MAX 16
struct dunit_local_info {
    uint32_t version, size, kind, max_packet, max_packets, state, reserved[2];
};
static inline int dunit_local_query(int fd, struct dunit_local_info *info)
{
    long r=__syscall(DUNIT_LOCAL_PACKET_OP,0,fd,info,sizeof *info,0,0);
    if(r<0) return 0;
    return info->version==1 && info->size==sizeof *info && info->kind==1
        && info->max_packet==DUNIT_LOCAL_PACKET_MAX && info->max_packets==8
        && !info->reserved[0] && !info->reserved[1];
}
static inline long dunit_local_name(const struct dunit_local_info *i,
    int peer, struct sockaddr *addr, socklen_t *len)
{
    if(!addr || !len) return -EFAULT;
    if(peer && !(i->state&1)) return -ENOTCONN;
    struct sockaddr_un value={.sun_family=AF_UNIX};
    const socklen_t actual=offsetof(struct sockaddr_un,sun_path);
    socklen_t n=*len < actual ? *len : actual;
    memcpy(addr,&value,n); *len=actual; return 0;
}
static inline long dunit_local_option(int level,int opt,void *value,socklen_t *len)
{
    if(!value||!len)return -EFAULT;
    if(level!=SOL_SOCKET)return -ENOPROTOOPT;
    int out;
    switch(opt) {
    case SO_TYPE: out=SOCK_SEQPACKET;break;
    case SO_DOMAIN: out=AF_UNIX;break;
    case SO_PROTOCOL: out=0;break;
    case SO_ERROR: out=0;break; /* no asynchronous pending errors in ABI 122 */
    default: return -ENOPROTOOPT;
    }
    if(*len<sizeof out)return -EINVAL;
    memcpy(value,&out,sizeof out);*len=sizeof out;return 0;
}
/* Only a typed native local endpoint reaches these helpers. The kernel
 * checks that type again in op1/op2, so no regular-file I/O fallback. */
static inline long dunit_local_message(int fd,struct msghdr *m,int flags,int receive)
{
    if(!m)return -EFAULT;
    if(flags&~(receive ? (MSG_DONTWAIT|MSG_CMSG_CLOEXEC|MSG_NOSIGNAL) : (MSG_DONTWAIT|MSG_NOSIGNAL)))
        return -EOPNOTSUPP;
    if(m->msg_name||m->msg_namelen)return -EOPNOTSUPP;
    if(m->msg_iovlen<0||m->msg_iovlen>DUNIT_LOCAL_PACKET_IOV_MAX)return -EINVAL;
    if(m->msg_iovlen&&!m->msg_iov)return -EFAULT;
    /* Ancillary transmission is not supported. An empty receive buffer
       for ancillary data may be provided, but no descriptors are returned. */
    if(!receive && m->msg_controllen)return -EOPNOTSUPP;
    if(receive && m->msg_controllen&&!m->msg_control)return -EFAULT;
    unsigned char buf[DUNIT_LOCAL_PACKET_MAX];
    size_t total=0;
    for(int j=0;j<m->msg_iovlen;++j) {
        size_t n=m->msg_iov[j].iov_len;
        if(n&&!m->msg_iov[j].iov_base)return -EFAULT;
        if(!receive&&n>sizeof buf-total)return -EMSGSIZE;
        if(n>sizeof buf-total)n=sizeof buf-total;
        if(!receive&&n)memcpy(buf+total,m->msg_iov[j].iov_base,n);
        total+=n;
    }
    long r=__syscall(DUNIT_LOCAL_PACKET_OP,receive?2:1,fd,buf,total,0,0);
    if(r<0||!receive)return r;
    size_t left=r,offset=0;
    for(int j=0;j<m->msg_iovlen&&left;++j) {
        size_t n=m->msg_iov[j].iov_len < left ? m->msg_iov[j].iov_len : left;
        if(n)memcpy(m->msg_iov[j].iov_base,buf+offset,n);
        offset+=n;left-=n;
    }
    m->msg_controllen=0; m->msg_flags=0; m->msg_namelen=0;
    return r;
}
#endif
