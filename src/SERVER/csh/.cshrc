# ~/.cshrc for data3-server (HOME=/app)

set path = (/app/bin $path)

if ($?prompt) then
    # /app is read-only under a random UID, so keep history in /tmp
    set histfile = /tmp/.history
    set history = 200
    set savehist = 1000
    set filec

    alias ls 'ls -F'

    if (! $?NF_VERSION) setenv NF_VERSION unknown
    if (! $?ZT_LOG_DIR) setenv ZT_LOG_DIR /app/log
    if (! $?HOSTNAME) setenv HOSTNAME $HOST

    set prompt = "${HOSTNAME}:%~:%h % "

    echo "=================================================="
    echo " ZamTok data3-server"
    echo "--------------------------------------------------"
    echo " POD        : $HOSTNAME"
    echo " VERSION    : $NF_VERSION"
    echo " LOG DIR    : $ZT_LOG_DIR  (cd log)"
    echo " LATEST LOG : `ls -t $ZT_LOG_DIR |& head -1`"
    echo "=================================================="
endif
