DECK_CACHE="${XDG_CACHE_HOME:-${HOME}/.cache}/bgame"
DECK_LAST="${DECK_CACHE}/deck"
DECK_SSH="ssh -o PreferredAuthentications=publickey -o ConnectTimeout=5 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
DECK_SSH="${DECK_SSH} -o ControlMaster=auto -o ControlPersist=10m -o ControlPath=${XDG_RUNTIME_DIR:-${DECK_CACHE}}/bgame-deck-%r@%h"
DECK_SSH="${DECK_SSH} -o ServerAliveInterval=5 -o ServerAliveCountMax=2"
DECK_TITLE=$(printf '%s' "${APP:-}" | sed 's/[^A-Za-z0-9_.]/_/g; s/^[^A-Za-z_]/_&/')

DEVKIT_REPO=https://gitlab.steamos.cloud/devkit/steamos-devkit.git
DEVKIT_COMMIT=c47b24ef2087a844d45edc51aadd7b4bee5449dd
DEVKIT_DIR="${DECK_CACHE}/steamos-devkit"

DECK_GDB_PORT=2345
DECK_START_TIMEOUT=60

deck_browse() {
	if ! command -v avahi-browse > /dev/null
	then
		return 0
	fi

	avahi-browse -rptk _steamos-devkit._tcp | while IFS=';' read -r EVENT _ PROTO NAME _ _ HOST ADDR PORT _
	do
		if [ "${EVENT}" = "=" ] && [ "${PROTO}" = "IPv4" ]
		then
			printf '%s %s %s %s\n' "${NAME}" "${HOST}" "${ADDR}" "${PORT}"
		fi
	done | sort -u -k1,1
}

deck_find() {
	DECK_MATCH=
	if [ -f "${DECK_LAST}" ]
	then
		read -r DECK_NAME DECK_HOST DECK_ADDR DECK_PORT < "${DECK_LAST}"
		case "${DECK:-${DECK_NAME}}" in
			"${DECK_NAME}" | "${DECK_HOST}" | "${DECK_ADDR}")
				if curl -s --fail --max-time 2 -o /dev/null "http://${DECK_ADDR}:${DECK_PORT}/login-name"
				then
					DECK_MATCH="${DECK_NAME} ${DECK_HOST} ${DECK_ADDR} ${DECK_PORT}"
				fi
				;;
		esac
	fi

	if [ -z "${DECK_MATCH}" ]
	then
		DECK_FOUND=$(deck_browse)

		if [ -n "${DECK:-}" ]
		then
			DECK_MATCH=$(printf '%s\n' "${DECK_FOUND}" | awk -v deck="${DECK}" '$1 == deck || $2 == deck || $3 == deck')
			if [ -z "${DECK_MATCH}" ]
			then
				DECK_MATCH="${DECK} ${DECK} ${DECK} 32000"
			fi
		elif [ -z "${DECK_FOUND}" ]
		then
			echo "No Steam Deck found, remembered or over mDNS (avahi-browse): set DECK to its address" >&2
			exit 1
		elif [ "$(printf '%s\n' "${DECK_FOUND}" | wc -l)" -ne 1 ]
		then
			echo "Several Steam Decks found: set DECK to the name or the address of one" >&2
			printf '%s\n' "${DECK_FOUND}" | awk '{ print "  " $1 " (" $3 ")" }' >&2
			exit 1
		else
			DECK_MATCH=${DECK_FOUND}
		fi
	fi

	read -r DECK_NAME DECK_HOST DECK_ADDR DECK_PORT <<EOF
${DECK_MATCH}
EOF
	DECK_LOGIN=$(curl -sS --fail --max-time 5 "http://${DECK_ADDR}:${DECK_PORT}/login-name")

	mkdir -p "$(dirname "${DECK_LAST}")"
	printf '%s\n' "${DECK_MATCH}" > "${DECK_LAST}"
}

deck_ssh() {
	${DECK_SSH} -n "${DECK_LOGIN}@${DECK_ADDR}" "$@"
}

deck_ssh_stdin() {
	${DECK_SSH} "${DECK_LOGIN}@${DECK_ADDR}" "$@"
}

deck_sync_utils() {
	if [ "$(git -C "${DEVKIT_DIR}" rev-parse HEAD 2> /dev/null)" != "${DEVKIT_COMMIT}" ]
	then
		mkdir -p "${DEVKIT_DIR}"
		git -C "${DEVKIT_DIR}" init -q
		git -C "${DEVKIT_DIR}" fetch -q --depth 1 "${DEVKIT_REPO}" "${DEVKIT_COMMIT}"
		git -C "${DEVKIT_DIR}" checkout -q --detach FETCH_HEAD
	fi

	rsync -a --chmod=Du=rwx,Dgo=rx,Fu=rwx,Fog=rx -e "${DECK_SSH}" \
		"${DEVKIT_DIR}/client/devkit-utils/" \
		"${DECK_LOGIN}@${DECK_ADDR}:devkit-utils/"
}

deck_quote() {
	printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

deck_write_launcher() {
	DECK_COMMAND=$1
	shift
	for DECK_ARG in "$@"
	do
		DECK_COMMAND="${DECK_COMMAND} $(deck_quote "${DECK_ARG}")"
	done

	deck_ssh_stdin "cat > devkit-game/${DECK_TITLE}/launch.sh && chmod +x devkit-game/${DECK_TITLE}/launch.sh" <<EOF
#!/bin/sh
cd "\$(dirname "\$0")"
exec stdbuf -oL ${DECK_COMMAND} > output.log 2>&1
EOF
}

deck_register() {
	REGISTERED=$(deck_ssh_stdin sh -s 2>&1 <<EOF || true
python3 devkit-utils/steam-client-create-shortcut --parms '{"gameid": "${DECK_TITLE}", "directory": "'"\${HOME}"'/devkit-game/${DECK_TITLE}", "argv": ["launch.sh"], "env": {}, "settings": {"steam_play": "0", "compat_tool": "SteamLinuxRuntime_4"}, "force_appid": "", "lepton_args": ""}'
EOF
	)
	case "${REGISTERED}" in
		*'{"success":'*)
			;;
		*)
			echo "Steam on ${DECK_NAME} did not register ${APP}:" >&2
			printf '%s\n' "${REGISTERED}" >&2
			return 1
			;;
	esac
}

deck_run_game() {
	DECK_LOG="devkit-game/${DECK_TITLE}/output.log"
	if ! DECK_STARTED=$(deck_ssh "rm -f ${DECK_LOG} && python3 devkit-utils/steam-devkit-rpc run-game gameid=${DECK_TITLE} 2>&1 && timeout ${DECK_START_TIMEOUT} sh -c 'until [ -e ${DECK_LOG} ]; do sleep 0.2; done'" 2>&1)
	then
		echo "Steam on ${DECK_NAME} did not run the launcher of ${APP}:" >&2
		printf '%s\n' "${DECK_STARTED}" | grep -v -e 'steam://' -e '^Sending command line:$' >&2
		return 1
	fi
}
