// la fonction cor doit remmener un schema avec le wifi au a l'entoure
import httplib
import s256

lt localiseConnect = httplib.get("http://ip-api.com/json/").json()
lt localise = localiseConnect["city"]
println(f"Vous etes localiser a {localise}")
lt dechiffreWifiPass = s256.decrypt("wifi_password_encrypted")
r println("Le mot de passe du wifi est: {dechiffreWifiPass}")
