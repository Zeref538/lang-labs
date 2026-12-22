"""Save an application, wait for the 201, kill the server at once, start it again: is it still there?

python crash_test.py          the settings we ship
python crash_test.py default  the database's own default, which writes up to half a second later
Needs the jar: ./mvnw package. Takes about 3 minutes: after a crash the database waits 10 seconds
to be sure no other server still has the file open."""
import json, socket, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path

ROUNDS = 12
JAR = next(Path(__file__).parent.glob("target/applications-api-*.jar")).resolve()
extra = ["--spring.datasource.url=jdbc:hsqldb:file:./data/applications"] if sys.argv[1:] == ["default"] else []
with socket.socket() as s:
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]


def call(body=None):
    request = urllib.request.Request(f"http://127.0.0.1:{port}/applications", body and json.dumps(body).encode(),
                                     {"Content-Type": "application/json"})
    return json.load(urllib.request.urlopen(request, timeout=5))


def start(folder):
    server = subprocess.Popen(["java", "-jar", JAR, f"--server.port={port}", *extra], cwd=folder, stdout=subprocess.DEVNULL)
    for _ in range(240):
        try:
            call()
            return server
        except OSError:
            time.sleep(0.25)
    server.kill()
    sys.exit("the server did not start")


lost = 0
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
    server = start(folder)
    for i in range(ROUNDS):
        saved = call({"company": f"Company {i}", "role": "Intern"})["id"]
        server.kill()
        server.wait()
        server = start(folder)
        lost += saved not in [a["id"] for a in call()]
    server.kill()
    server.wait()
print(f"{sys.argv[1:] or 'shipped'}: lost {lost} of {ROUNDS} confirmed saves")
sys.exit(lost > 0)
