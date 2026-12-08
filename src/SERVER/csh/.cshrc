# ~/.cshrc for data3-server (HOME=/app)

set path = (/app/bin $path)

if ($?prompt) then
    # /app is read-only under a random UID, so keep history in /tmp
    set histfile = /tmp/.history
    set history = 200
    set savehist = 1000
    set filec

    # Aliases follow tif-0 (~/.alias)
    alias ls   'ls -CF --color=tty'
    alias l    'ls -algFq'
    alias ll   'ls -lF'
    alias lla  'ls -laF'
    alias lt   'ls -lrtF'
    alias cp   '/bin/cp -i'
    alias rm   '/bin/rm -i'
    alias mv   '/bin/mv -i'
    alias md   'mkdir'
    alias rd   'rmdir'
    alias g    'grep -n --color=auto'
    alias grep 'grep --color=auto'
    alias ff   'find . -name "\!*" -print'
    alias psg  'ps -ef | grep \!* | grep -v grep'
    alias h    'history \!* | tail -n 39 | more'
    alias bdf  'df -k'
    alias c    'clear'
    alias j    'jobs'
    alias vir  'vi -R'
    alias so   'source ~/.cshrc'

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
    # /bin/ls: the ls alias adds -C, which would put several names on one line
    echo " LATEST LOG : server/`/bin/ls -t $ZT_LOG_DIR/server |& head -1`"
    echo "=================================================="
endif
