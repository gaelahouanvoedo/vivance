from datetime import datetime


def format_money(amount: int) -> str:
    return f"{amount:,}".replace(",", " ")


def household_summary(save: dict) -> str:
    return f"Jour {save.get('day', 1)}   ·   Budget {format_money(save.get('money', 0))}"


def format_date(iso) -> str:
    try:
        return datetime.fromisoformat(iso).strftime("%d/%m/%Y à %H:%M")
    except (TypeError, ValueError):
        return "date inconnue"
