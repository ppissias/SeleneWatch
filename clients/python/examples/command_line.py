"""What the other examples share: join the group given on the command line."""

import argparse
import logging

from selenewatch_collab import Station, request_join


def join(description: str, role: str) -> Station:
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("url", help="the server URL that the host gave you")
    parser.add_argument("invite", help="your single-use invite code")
    parser.add_argument("nickname", help='your name in the group, for example "Athens 8 inch"')
    parser.add_argument("site", help="a rough place such as a city, never exact coordinates")
    parser.add_argument("--aperture", type=int, default=0, metavar="MM", help="your telescope's aperture")
    options = parser.parse_args()
    logging.basicConfig(format="%(levelname)s %(message)s")

    request = request_join(options.url, options.invite, nickname=options.nickname, site_group=options.site,
                           role=role, aperture_mm=options.aperture)
    print("Tell the host this code:", request.verification_code)
    station = request.wait()
    print("The host has let you in.")
    return station
