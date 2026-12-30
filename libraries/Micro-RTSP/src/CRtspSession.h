#pragma once

#include "LinkedListElement.h"
#include "CStreamer.h"
#include "platglue.h"

// supported command types
enum RTSP_CMD_TYPES
{
    RTSP_OPTIONS,
    RTSP_DESCRIBE,
    RTSP_SETUP,
    RTSP_PLAY,
    RTSP_TEARDOWN,
    RTSP_UNKNOWN
};

#define RTSP_BUFFER_SIZE       10000    // for incoming requests, and outgoing responses
#define RTSP_PARAM_STRING_MAX  200
#define MAX_HOSTNAME_LEN       256

class CRtspSession : public LinkedListElement
{
public:
    CRtspSession( SOCKET aRtspClient, CStreamer * aStreamer );
    ~CRtspSession();

    RTSP_CMD_TYPES Handle_RtspRequest( char *aRequest, unsigned aRequestSize );
    int            GetStreamID();

    /**
       Read from our socket, parsing commands as possible.

       return false if the read timed out
     */
    bool handleRequests(uint32_t readTimeoutMs);

    bool m_streaming;
    bool m_stopped;

    void InitTransport(u_short aRtpPort, u_short aRtcpPort);

    bool isTcpTransport() { return m_TcpTransport; }
    SOCKET& getClient() { return m_RtspClient; }
    
    uint16_t getRtpClientPort() { return m_RtpClientPort; }

    bool debug; /// set to true to get a load of output
private:
    void newCommandInit();
    bool ParseRtspRequest( char * aRequest, unsigned aRequestSize );
    char const * DateHeader();

    // RTSP request command handlers
    void Handle_RtspOPTION();
    void Handle_RtspDESCRIBE();
    void Handle_RtspSETUP();
    void Handle_RtspPLAY();

    // CamCar patch: HTTP-Basic auth. checkAuthHeader() validates one
    // "Authorization:" value against the streamer's device password (blank or
    // "camcar" username accepted); Handle_RtspUnauthorized() emits 401.
    bool checkAuthHeader( char *value );
    void Handle_RtspUnauthorized();

    // global session state parameters
    int m_RtspSessionID;
    SOCKET m_Client;
    SOCKET m_RtspClient;                                      /// RTSP socket of that session
    int m_StreamID;                                           /// number of simulated stream of that session
    IPPORT m_ClientRTPPort;                                   /// client port for UDP based RTP transport
    IPPORT m_ClientRTCPPort;                                  /// client port for UDP based RTCP transport
    bool m_TcpTransport;                                      /// if Tcp based streaming was activated
    bool m_HoldsUdpTransport;                                 // CamCar patch: release only what this session took
    CStreamer    * m_Streamer;                                /// the UDP or TCP streamer of that session

    // parameters of the last received RTSP request
    RTSP_CMD_TYPES m_RtspCmdType;                             /// command type (if any) of the current request
    char m_CommandPresentationPart[RTSP_PARAM_STRING_MAX];        /// stream name pre suffix
    char m_CommandStreamPart[RTSP_PARAM_STRING_MAX];              /// stream name suffix
    char m_CommandHostPort[MAX_HOSTNAME_LEN];                     /// host:port part of the URL
    unsigned m_CSeq;                                          /// RTSP command sequence number
    unsigned m_ContentLength;                                 /// SDP string size

    uint16_t m_RtpClientPort;      // RTP receiver port on client (in host byte order!)
    uint16_t m_RtcpClientPort;     // RTCP receiver port on client (in host byte order!)

    // CamCar patch: the request-gluing buffer/cursor/state used to be function
    // statics in handleRequests(), shared by ALL sessions. With multiple
    // concurrent RTSP sessions (which CamCar supports) a partial request from
    // one session bled into another's parse. Per-session members fix that.
    enum HdrState { hdrStateUnknown, hdrStateGotMethod, hdrStateInvalid };
    unsigned m_RecvBufPos;                 // cursor into m_RecvBuf
    HdrState m_HdrState;                    // header-parse state across reads
    char     m_RecvBuf[RTSP_BUFFER_SIZE];   // per-session request/response buffer

    bool     m_Authenticated;               // CamCar patch: this request carried valid Basic auth
};
